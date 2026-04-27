#include "dht11.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "rom/ets_sys.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "dht11";

static gpio_num_t s_dht11_pin = DHT11_GPIO_PIN;

// 微秒级延时（使用 ets_delay_us）
static inline void delay_us(uint32_t us)
{
    ets_delay_us(us);
}

// 设置引脚为输出模式
static void set_output(void)
{
    gpio_set_direction(s_dht11_pin, GPIO_MODE_OUTPUT);
}

// 设置引脚为输入模式（上拉）
static void set_input(void)
{
    gpio_set_direction(s_dht11_pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(s_dht11_pin, GPIO_PULLUP_ONLY);
}

// 设置引脚电平
static void set_level(uint32_t level)
{
    gpio_set_level(s_dht11_pin, level);
}

// 读取引脚电平
static int get_level(void)
{
    return gpio_get_level(s_dht11_pin);
}

// 等待引脚电平变化，返回等待时间（微秒），超时返回 -1
static int wait_for_level(int level, uint32_t timeout_us)
{
    uint32_t count = 0;
    while (get_level() != level) {
        if (++count >= timeout_us) {
            return -1;
        }
        delay_us(1);
    }
    return count;
}

esp_err_t dht11_init(gpio_num_t gpio_pin)
{
    s_dht11_pin = gpio_pin;

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << s_dht11_pin),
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

    // 初始状态为高电平
    set_output();
    set_level(1);

    ESP_LOGI(TAG, "DHT11 initialized on GPIO %d", s_dht11_pin);
    return ESP_OK;
}

esp_err_t dht11_read(dht11_data_t *data)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // 清零数据
    memset(data, 0, sizeof(dht11_data_t));

    // 步骤1: 主机拉低总线至少 18ms（启动信号）
    set_output();
    set_level(0);
    vTaskDelay(pdMS_TO_TICKS(20));  // 20ms

    // 步骤2: 主机拉高 20-40us
    set_level(1);
    delay_us(30);

    // 步骤3: 切换到输入模式，等待 DHT11 响应
    set_input();

    portDISABLE_INTERRUPTS();

    // 步骤4: 等待 DHT11 拉低（80us响应信号）
    if (wait_for_level(0, 200) < 0) {
        portENABLE_INTERRUPTS();
        ESP_LOGW(TAG, "Timeout waiting for DHT11 to pull low");
        return ESP_ERR_TIMEOUT;
    }

    // 步骤5: 等待 DHT11 拉高（80us响应信号）
    if (wait_for_level(1, 200) < 0) {
        portENABLE_INTERRUPTS();
        ESP_LOGW(TAG, "Timeout waiting for DHT11 to pull high");
        return ESP_ERR_TIMEOUT;
    }

    // 步骤6: 开始接收 40 位数据
    uint8_t buffer[5] = {0};  // 5 字节 = 40 位

    for (int byte_idx = 0; byte_idx < 5; byte_idx++) {
        uint8_t byte = 0;
        for (int bit_idx = 0; bit_idx < 8; bit_idx++) {
            // 等待低电平开始（50us开始信号）
            if (wait_for_level(0, 200) < 0) {
                portENABLE_INTERRUPTS();
                ESP_LOGW(TAG, "Timeout waiting for bit start");
                return ESP_ERR_TIMEOUT;
            }

            // 等待高电平
            if (wait_for_level(1, 200) < 0) {
                portENABLE_INTERRUPTS();
                ESP_LOGW(TAG, "Timeout waiting for bit high");
                return ESP_ERR_TIMEOUT;
            }

            // 延时 40us 后检测电平
            delay_us(40);

            // 如果还是高电平，表示数据位为 1（70us高电平）
            // 如果已经变为低电平，表示数据位为 0（26-28us高电平）
            if (get_level() == 1) {
                byte |= (1 << (7 - bit_idx));
                // 等待高电平结束
                if (wait_for_level(0, 200) < 0) {
                    portENABLE_INTERRUPTS();
                    ESP_LOGW(TAG, "Timeout waiting for bit high end");
                    return ESP_ERR_TIMEOUT;
                }
            }
        }
        buffer[byte_idx] = byte;
    }

    portENABLE_INTERRUPTS();

    // 解析数据
    data->humidity_int = buffer[0];
    data->humidity_dec = buffer[1];
    data->temperature_int = buffer[2];
    data->temperature_dec = buffer[3];
    data->checksum = buffer[4];

    // 校验数据
    data->valid = dht11_check_checksum(data);

    if (!data->valid) {
        ESP_LOGW(TAG, "Checksum failed: %d + %d + %d + %d != %d",
                 data->humidity_int, data->humidity_dec,
                 data->temperature_int, data->temperature_dec,
                 data->checksum);
        return ESP_ERR_INVALID_CRC;
    }

    // 恢复输出高电平
    set_output();
    set_level(1);

    ESP_LOGD(TAG, "Read OK: temp=%d.%d, hum=%d.%d",
             data->temperature_int, data->temperature_dec,
             data->humidity_int, data->humidity_dec);

    return ESP_OK;
}

float dht11_get_temperature(const dht11_data_t *data)
{
    if (data == NULL || !data->valid) {
        return -999.0f;  // 错误值
    }
    return (float)data->temperature_int + (float)data->temperature_dec / 10.0f;
}

float dht11_get_humidity(const dht11_data_t *data)
{
    if (data == NULL || !data->valid) {
        return -999.0f;  // 错误值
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
