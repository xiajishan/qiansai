#include "dht11.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "driver/rmt_rx.h"
#include "driver/gpio.h"
#include "rom/ets_sys.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "dht11";

// RMT 分辨率: 1MHz, 1 tick = 1us
#define DHT11_RMT_RESOLUTION_HZ    (1 * 1000 * 1000)

// DHT11 时序常量 (单位: us)
#define DHT11_START_LOW_US         18000
#define DHT11_START_HIGH_US        40
#define DHT11_BIT_THRESHOLD_US     45      // 0/1 判决阈值
#define DHT11_RX_TIMEOUT_MS        100
#define DHT11_MAX_SYMBOLS          128

static gpio_num_t s_dht11_pin = DHT11_GPIO_PIN;
static rmt_channel_handle_t s_rx_ch = NULL;
static SemaphoreHandle_t s_rx_sem = NULL;
static rmt_symbol_word_t s_raw_symbols[DHT11_MAX_SYMBOLS];
static size_t s_rx_count = 0;

// RMT RX 完成回调
static bool IRAM_ATTR dht11_rx_done_callback(rmt_channel_handle_t channel,
                                              const rmt_rx_done_event_data_t *edata,
                                              void *user_data)
{
    BaseType_t high_task_wakeup = pdFALSE;
    s_rx_count = edata->num_symbols;
    xSemaphoreGiveFromISR(s_rx_sem, &high_task_wakeup);
    return high_task_wakeup == pdTRUE;
}

// 微秒延时
static inline void delay_us(uint32_t us)
{
    ets_delay_us(us);
}

esp_err_t dht11_init(gpio_num_t gpio_pin)
{
    s_dht11_pin = gpio_pin;

    // --- 配置 GPIO 为输出（用于起始信号）---
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << gpio_pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GPIO config failed: %s", esp_err_to_name(ret));
        return ret;
    }
    gpio_set_level(gpio_pin, 1);  // 初始高电平

    // --- 创建 RMT RX 通道 ---
    rmt_rx_channel_config_t rx_config = {
        .gpio_num = gpio_pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = DHT11_RMT_RESOLUTION_HZ,
        .mem_block_symbols = 128,
    };
    ret = rmt_new_rx_channel(&rx_config, &s_rx_ch);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Create RX channel failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // --- 注册 RX 回调 ---
    rmt_rx_event_callbacks_t cbs = {
        .on_recv_done = dht11_rx_done_callback,
    };
    ret = rmt_rx_register_event_callbacks(s_rx_ch, &cbs, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Register RX callbacks failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // --- 创建信号量 ---
    s_rx_sem = xSemaphoreCreateBinary();
    if (s_rx_sem == NULL) {
        ESP_LOGE(TAG, "Create semaphore failed");
        return ESP_ERR_NO_MEM;
    }

    // 初始状态: RX 禁用 (GPIO 由用户控制)
    // 不要使能 RX, 否则 GPIO 被 RMT 占用
    ESP_LOGI(TAG, "DHT11 RMT initialized on GPIO %d", gpio_pin);
    return ESP_OK;
}

/**
 * @brief 从 RMT 符号中解码 DHT11 数据
 *
 * RMT 从起始信号结束后立即开始接收，会捕获完整的响应序列:
 *   [起始信号尾部高电平] + [DHT响应低80us, 高80us] + 40位 [低50us, 高26us(0) 或 70us(1)]
 *
 * 解码策略: 收集所有高电平时长, 取最后 40 个作为数据位
 *           (前面的高电平是起始信号尾部和前导, 应跳过)
 */
static esp_err_t dht11_decode_rmt(const rmt_symbol_word_t *symbols,
                                   size_t num_symbols,
                                   dht11_data_t *data)
{
    if (num_symbols < 2) {
        ESP_LOGW(TAG, "Too few RMT symbols: %d", num_symbols);
        return ESP_ERR_TIMEOUT;
    }

    // 收集所有高电平时长 (最多 44 个: 起始尾+前导+40位+余量)
    uint16_t high_durs[44];
    size_t high_idx = 0;

    for (size_t i = 0; i < num_symbols; i++) {
        if (symbols[i].duration0 > 0 && symbols[i].level0 == 1) {
            if (high_idx < 44) high_durs[high_idx++] = symbols[i].duration0;
        }
        if (symbols[i].duration1 > 0 && symbols[i].level1 == 1) {
            if (high_idx < 44) high_durs[high_idx++] = symbols[i].duration1;
        }
    }

    ESP_LOGD(TAG, "RMT captured %d symbols, %d high durations", num_symbols, high_idx);

    // 需要至少 40 个高电平 (40 个数据位, 前导可能因 RMT 启动延迟而丢失)
    if (high_idx < 40) {
        ESP_LOGW(TAG, "Too few high durations: %d (need >= 40). "
                       "Check DHT11 wiring/power!", high_idx);
        return ESP_ERR_TIMEOUT;
    }

    // 取最后 40 个高电平时长作为数据位
    // (可能含起始信号尾部 + 响应前导, 从末尾倒数 40 个最安全)
    size_t data_offset = high_idx - 40;

    uint8_t buffer[5] = {0};
    for (int bit = 0; bit < 40; bit++) {
        if (high_durs[data_offset + bit] >= DHT11_BIT_THRESHOLD_US) {
            buffer[bit / 8] |= (1 << (7 - (bit % 8)));
        }
    }

    data->humidity_int = buffer[0];
    data->humidity_dec = buffer[1];
    data->temperature_int = buffer[2];
    data->temperature_dec = buffer[3];
    data->checksum = buffer[4];
    data->valid = dht11_check_checksum(data);

    if (!data->valid) {
        ESP_LOGW(TAG, "Checksum failed: %02x+%02x+%02x+%02x != %02x",
                 buffer[0], buffer[1], buffer[2], buffer[3], buffer[4]);
        ESP_LOGW(TAG, "Raw buffer: [%02x %02x %02x %02x %02x]",
                 buffer[0], buffer[1], buffer[2], buffer[3], buffer[4]);
        return ESP_ERR_INVALID_CRC;
    }

    return ESP_OK;
}

esp_err_t dht11_read(dht11_data_t *data)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(data, 0, sizeof(dht11_data_t));

    // ===== 阶段1: GPIO 发送起始信号 =====
    gpio_set_direction(s_dht11_pin, GPIO_MODE_OUTPUT);
    gpio_set_level(s_dht11_pin, 0);
    vTaskDelay(pdMS_TO_TICKS(20));       // 拉低 20ms

    gpio_set_level(s_dht11_pin, 1);
    delay_us(30);                        // 拉高 ~30us

    // 切换到输入模式
    gpio_set_direction(s_dht11_pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(s_dht11_pin, GPIO_PULLUP_ONLY);

    // ===== 阶段2: 立即启动 RMT RX 捕获完整响应 =====
    // 不再手动轮询 GPIO! 否则会错过数据位的起始部分
    esp_err_t ret = rmt_enable(s_rx_ch);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Enable RX failed: %s", esp_err_to_name(ret));
        goto restore;
    }

    // 清空可能残留的信号量
    xSemaphoreTake(s_rx_sem, 0);

    rmt_receive_config_t rx_config = {
        .signal_range_min_ns = 1000,     // 过滤 <1us 毛刺
        .signal_range_max_ns = 500000,   // 单电平 >500us 则结束接收
    };
    ret = rmt_receive(s_rx_ch, s_raw_symbols, sizeof(s_raw_symbols), &rx_config);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "rmt_receive start failed: %s", esp_err_to_name(ret));
        rmt_disable(s_rx_ch);
        goto restore;
    }

    // 等待 RMT 接收完成 (ISR 回调会 give 信号量)
    if (xSemaphoreTake(s_rx_sem, pdMS_TO_TICKS(DHT11_RX_TIMEOUT_MS)) != pdTRUE) {
        ESP_LOGW(TAG, "RMT RX timeout (no response from DHT11?)");
        rmt_disable(s_rx_ch);
        ret = ESP_ERR_TIMEOUT;
        goto restore;
    }

    // 解码 RMT 捕获的符号
    ret = dht11_decode_rmt(s_raw_symbols, s_rx_count, data);

    // 关闭 RMT RX
    rmt_disable(s_rx_ch);

restore:
    // 恢复 GPIO 为输出高电平
    gpio_set_direction(s_dht11_pin, GPIO_MODE_OUTPUT);
    gpio_set_pull_mode(s_dht11_pin, GPIO_PULLUP_ONLY);
    gpio_set_level(s_dht11_pin, 1);

    return ret;
}

float dht11_get_temperature(const dht11_data_t *data)
{
    if (data == NULL || !data->valid) {
        return -999.0f;
    }
    return (float)data->temperature_int + (float)data->temperature_dec / 10.0f;
}

float dht11_get_humidity(const dht11_data_t *data)
{
    if (data == NULL || !data->valid) {
        return -999.0f;
    }
    return (float)data->humidity_int + (float)data->humidity_dec / 10.0f;
}

bool dht11_check_checksum(const dht11_data_t *data)
{
    if (data == NULL) {
        return false;
    }
    uint8_t sum = data->humidity_int + data->humidity_dec +
                  data->temperature_int + data->temperature_dec;
    return (sum == data->checksum);
}
