#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "espnow_sender.h"
#include "elevator_ctrl.h"
#include "onenet_mqtt.h"
#include "dht11.h"
#include "mq2.h"
#include "feishu_alert.h"
#include "sdcard.h"
#include "audio_player.h"
#include <stdio.h>
#include <string.h>

/* GPIO for fan control */
#define FAN_GPIO_PIN    GPIO_NUM_10
gpio_num_t g_fan_gpio_pin = FAN_GPIO_PIN;  /* Global for external access */

/* mimiclaw MAC — 烧录前先用 idf.py monitor 查看 mimiclaw 启动日志里的 MAC 地址，填在这里 */
const uint8_t MIMICLAW_MAC[6] = {0xB4, 0x3A, 0x45, 0xA6, 0xB9, 0xD8};

static const char *TAG = "bridge";

static volatile bool g_elevator_locked = false;
 
/* UART2 — K230 side */
#define UART2_PORT  UART_NUM_2
#define UART2_TX    19
#define UART2_RX    20

/* UART1 — slave board side */
#define UART1_PORT  UART_NUM_1
#define UART1_TX    17
#define UART1_RX    18
#define UART1_BAUD  9600

/* UART2 — K230 side */
#define UART2_BAUD  115200

#define BUF_SIZE    256

static void uart_setup(uart_port_t port, int tx, int rx, int baud)
{
    uart_config_t cfg = {
        .baud_rate  = baud,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_param_config(port, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(port, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    ESP_ERROR_CHECK(uart_driver_install(port, BUF_SIZE * 2, BUF_SIZE * 2, 0, NULL, 0));
    uart_flush(port);
    ESP_LOGI(TAG, "UART%d ready TX=%d RX=%d baud=%d", port, tx, rx, baud);
}

/* ATD command for phone call */
#define ATD_CMD "2#ATD15870932810;\r"
#define ATD_CMD_LEN 19

/* 危险等级阈值 — A组('1'/'3'/'4')累计计数触发 */
#define WARNING_THRESHOLD   4    // 警告: 锁电梯
#define DANGER_THRESHOLD    8    // 危险: 拨号 + ESP-NOW

/* K230危险字符 → SD卡音频文件映射 */
static const char *danger_audio(char c)
{
    switch (c) {
        case '1': return "/sdcard/EBIKE.WAV";
        case '2': return "/sdcard/HUOYAN.WAV";
        case '3': return "/sdcard/DIANPIN.WAV";
        case '4': return "/sdcard/GAS.WAV";
        case '5': return "/sdcard/SMOKING.WAV";
        default:  return NULL;
    }
}

/* Task: receive from K230 via UART2, danger level state machine */
static void uart2_rx_task(void *arg)
{
    uint8_t buf[BUF_SIZE];
    int danger_counter = 0;      /* A-group ('1'/'3'/'4') accumulation */
    bool warning_sent = false;
    bool danger_sent = false;

    while (1) {
        int len = uart_read_bytes(UART2_PORT, buf, sizeof(buf) - 1, pdMS_TO_TICKS(20));
        if (len <= 0) continue;

        buf[len] = '\0';
        ESP_LOGI(TAG, "[UART2] rx %d bytes: [%s]", len, buf);

        for (int i = 0; i < len; i++) {
            switch (buf[i]) {

            /* --- A-group: e-bike / battery / gas-cylinder, progressive escalation --- */
            case '1':
            case '3':
            case '4':
                danger_counter++;
                ESP_LOGI(TAG, "[DANGER] A-group counter=%d (char='%c')",
                         danger_counter, buf[i]);

                if (danger_counter == WARNING_THRESHOLD) {
                    audio_player_play_file(danger_audio(buf[i]));
                }
                if (danger_counter >= WARNING_THRESHOLD && !warning_sent) {
                    warning_sent = true;
                    g_elevator_locked = true;
                    uart_write_bytes(UART1_PORT, "1#1", 3);
                    ESP_LOGI(TAG, "[WARNING] elevator locked, sent '1#1'");
                }
                if (danger_counter >= DANGER_THRESHOLD && !danger_sent) {
                    danger_sent = true;
                    uart_write_bytes(UART1_PORT, ATD_CMD, ATD_CMD_LEN);
                    ESP_LOGI(TAG, "[DANGER] sent ATD cmd");
                    espnow_sender_send(MIMICLAW_MAC, (uint8_t *)"1", 1);
                    ESP_LOGI(TAG, "[DANGER] sent '1' via ESP-NOW");
                }
                break;

            /* --- flame: instant max danger (WARNING + DANGER both) --- */
            case '2':
                ESP_LOGI(TAG, "[DANGER] flame detected, instant max danger");
                audio_player_play_file(danger_audio('2'));
                if (!warning_sent) {
                    warning_sent = true;
                    g_elevator_locked = true;
                    uart_write_bytes(UART1_PORT, "1#1", 3);
                    ESP_LOGI(TAG, "[WARNING] elevator locked, sent '1#1'");
                }
                if (!danger_sent) {
                    danger_sent = true;
                    uart_write_bytes(UART1_PORT, ATD_CMD, ATD_CMD_LEN);
                    ESP_LOGI(TAG, "[DANGER] sent ATD cmd");
                    espnow_sender_send(MIMICLAW_MAC, (uint8_t *)"1", 1);
                    ESP_LOGI(TAG, "[DANGER] sent '1' via ESP-NOW");
                }
                break;

            /* --- cigarette/smoking: fan only, no lock/alarm --- */
            case '5':
                gpio_set_level(FAN_GPIO_PIN, 1);
                ESP_LOGI(TAG, "[FAN] cigarette/smoking detected, fan ON (GPIO %d)",
                         FAN_GPIO_PIN);
                audio_player_play_file(danger_audio('5'));
                break;

            /* --- clear: reset all state --- */
            case '0':
                ESP_LOGI(TAG, "[CLEAR] reset: counter was %d", danger_counter);
                danger_counter = 0;
                warning_sent = false;
                danger_sent = false;
                g_elevator_locked = false;
                uart_write_bytes(UART1_PORT, "1#0", 3);
                ESP_LOGI(TAG, "[UART1] sent '1#0' to slave");
                espnow_sender_send(MIMICLAW_MAC, (uint8_t *)"0", 1);
                ESP_LOGI(TAG, "[ESPNOW] sent '0' to mimiclaw");
                break;

            default:
                break;
            }
        }
    }
}

/* Task: receive from slave board via UART1 */
static void uart1_rx_task(void *arg)
{
    uint8_t buf[BUF_SIZE];

    while (1) {
        int len = uart_read_bytes(UART1_PORT, buf, sizeof(buf) - 1, pdMS_TO_TICKS(20));
        if (len <= 0) continue;

        buf[len] = '\0';
        if (buf[0] == '\0') continue;
        ESP_LOGI(TAG, "[UART1] rx from slave: [%s]", buf);

        /* Parse 1#3, 1#4, or 1#5 command */
        if (len >= 3 && buf[0] == '1' && buf[1] == '#') {
            if (buf[2] == '3') {
                gpio_set_level(FAN_GPIO_PIN, 1);
                ESP_LOGI(TAG, "[UART1] fan ON (GPIO %d)", FAN_GPIO_PIN);
            } else if (buf[2] == '4') {
                gpio_set_level(FAN_GPIO_PIN, 0);
                ESP_LOGI(TAG, "[UART1] fan OFF (GPIO %d)", FAN_GPIO_PIN);
            } else if (buf[2] == '5') {
                /* Reply ATD command */
                uart_write_bytes(UART1_PORT, ATD_CMD, ATD_CMD_LEN);
                ESP_LOGI(TAG, "[UART1] replied ATD cmd");
            } else if (len >= 5 && buf[2] == 'F' && buf[3] == ':') {
                /* Parse 1#F:X command and control elevator */
                int floor = buf[4] - '0';
                if (floor >= 1 && floor <= ELEVATOR_FLOORS) {
                    if (g_elevator_locked) {
                        ESP_LOGW(TAG, "[UART1] elevator locked, drop floor %d cmd", floor);
                    } else {
                        ESP_LOGI(TAG, "[UART1] elevator command: floor %d", floor);
                        elevator_cmd_send((elevator_cmd_t)floor);
                    }
                }
            }
        }

        /* Parse 3#CMD:xxx commands from other dev board */
        char *cmd3 = strstr((char *)buf, "3#CMD:");
        if (cmd3) {
            cmd3 += 6;  /* skip "3#CMD:" */
            if (strncmp(cmd3, "FLOOR=", 6) == 0) {
                int floor = cmd3[6] - '0';
                if (floor >= 1 && floor <= ELEVATOR_FLOORS) {
                    if (g_elevator_locked) {
                        ESP_LOGW(TAG, "[UART1] elevator locked, drop 3# floor %d", floor);
                    } else {
                        ESP_LOGI(TAG, "[UART1] 3#CMD elevator: floor %d", floor);
                        elevator_cmd_send((elevator_cmd_t)floor);
                    }
                }
            } else if (strncmp(cmd3, "ALARM", 5) == 0) {
                ESP_LOGI(TAG, "[UART1] 3#CMD ALARM, send ATD");
                uart_write_bytes(UART1_PORT, ATD_CMD, ATD_CMD_LEN);
            } else if (strncmp(cmd3, "FAN=", 4) == 0) {
                if (cmd3[4] == '1') {
                    gpio_set_level(FAN_GPIO_PIN, 1);
                    ESP_LOGI(TAG, "[UART1] 3#CMD fan ON");
                } else if (cmd3[4] == '0') {
                    gpio_set_level(FAN_GPIO_PIN, 0);
                    ESP_LOGI(TAG, "[UART1] 3#CMD fan OFF");
                }
            }
        }

        /* Parse 3#FACE:MATCH — face recognition unlock */
        if (strstr((char *)buf, "3#FACE:MATCH")) {
            espnow_uart_unlock();
            ESP_LOGI(TAG, "[UART1] face match, elevator unlocked");
        }

        /* Parse 3#PW:<password> — password unlock via UART */
        char *pw_cmd = strstr((char *)buf, "3#PW:");
        if (pw_cmd) {
            pw_cmd += 5;  /* skip "3#PW:" */
            char password[PASSWORD_MAX_LEN + 1] = {0};
            int pw_len = 0;
            while (pw_cmd[pw_len] != '\n' && pw_cmd[pw_len] != '\r'
                   && pw_cmd[pw_len] != '\0' && pw_len < PASSWORD_MAX_LEN) {
                password[pw_len] = pw_cmd[pw_len];
                pw_len++;
            }
            if (pw_len > 0 && espnow_check_password(password)) {
                espnow_uart_unlock();
                ESP_LOGI(TAG, "[UART1] password correct via UART, elevator unlocked");
            } else {
                ESP_LOGW(TAG, "[UART1] wrong password via UART: '%s'", password);
            }
        }
    }
}

/* Task: read DHT11 sensor and update temperature to OneNet */
static void dht11_read_task(void *arg)
{
    dht11_data_t dht_data;
    int read_fail_count = 0;
    bool temp_alert_sent = false;

    // 等待系统初始化完成
    vTaskDelay(pdMS_TO_TICKS(2000));

    ESP_LOGI(TAG, "DHT11 read task started");

    while (1) {
        esp_err_t ret = dht11_read(&dht_data);

        if (ret == ESP_OK && dht_data.valid) {
            float temperature = dht11_get_temperature(&dht_data);
            float humidity = dht11_get_humidity(&dht_data);

            ESP_LOGI(TAG, "[DHT11] Temperature: %.1f C, Humidity: %.1f %%", temperature, humidity);

            // 更新温湿度到 OneNet MQTT
            onenet_mqtt_update_temperature(temperature);
            onenet_mqtt_update_humidity(humidity);

            // 温度阈值检测
            if (temperature > 28.0f) {
                gpio_set_level(FAN_GPIO_PIN, 1);
                ESP_LOGI(TAG, "[AUTO] Temp %.1f > 28C, fan ON", temperature);
            }
            if (temperature > 40.0f && !temp_alert_sent) {
                temp_alert_sent = true;
                feishu_alert_send("电梯温度出现异常");
                ESP_LOGI(TAG, "[ALERT] Temp %.1f > 40C, Feishu alert sent", temperature);
            }
            // 温度降至38度以下时重置告警标志
            if (temperature < 38.0f) {
                temp_alert_sent = false;
            }

            // 发送温湿度到 P4 显示屏 (UART1)
            // 分两条发送，中间留 100ms 空闲让扩展器状态机超时退出
            char send_buf[48];
            int len1 = snprintf(send_buf, sizeof(send_buf), "3#DATA:TEMP=%d\r\n", (int)temperature);
            uart_write_bytes(UART1_PORT, send_buf, len1);
            uart_wait_tx_done(UART1_PORT, pdMS_TO_TICKS(50));
            vTaskDelay(pdMS_TO_TICKS(100));

            int len2 = snprintf(send_buf, sizeof(send_buf), "3#DATA:HUM=%d\r\n", (int)humidity);
            uart_write_bytes(UART1_PORT, send_buf, len2);
            uart_wait_tx_done(UART1_PORT, pdMS_TO_TICKS(50));

            read_fail_count = 0;
        } else {
            read_fail_count++;
            ESP_LOGW(TAG, "[DHT11] Read failed (%d times), error: %s", read_fail_count, esp_err_to_name(ret));

            // 连续失败超过5次，重置失败计数并继续
            if (read_fail_count > 5) {
                ESP_LOGE(TAG, "[DHT11] Too many failures, resetting...");
                read_fail_count = 0;
            }
        }

        // DHT11 最小读取间隔为 2 秒
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

/* Task: read MQ-2 sensor and update smoke PPM to OneNet */
static void mq2_read_task(void *arg)
{
    mq2_data_t mq2_data;
    int read_fail_count = 0;
    bool smoke_alert_sent = false;

    // 等待系统初始化完成
    vTaskDelay(pdMS_TO_TICKS(3000));

    ESP_LOGI(TAG, "MQ-2 read task started");

    while (1) {
        esp_err_t ret = mq2_read(&mq2_data);

        if (ret == ESP_OK && mq2_data.valid) {
            ESP_LOGI(TAG, "[MQ-2] Raw: %d, Voltage: %.2fV, RS: %.2fKΩ, PPM: %.2f",
                     mq2_data.raw_value, mq2_data.voltage, mq2_data.rs, mq2_data.ppm);

            // 更新烟雾 PPM 到 OneNet MQTT
            onenet_mqtt_update_smoke(mq2_data.ppm);

            // 烟雾浓度阈值检测
            if (mq2_data.ppm > 100.0f) {
                gpio_set_level(FAN_GPIO_PIN, 1);
                ESP_LOGI(TAG, "[AUTO] Smoke %.1f PPM > 100, fan ON", mq2_data.ppm);
                if (!smoke_alert_sent) {
                    smoke_alert_sent = true;
                    feishu_alert_send("电梯气体浓度出现异常");
                    ESP_LOGI(TAG, "[ALERT] Smoke %.1f PPM > 100, Feishu alert sent", mq2_data.ppm);
                }
            }
            // 烟雾浓度降至80 PPM以下时重置告警标志
            if (mq2_data.ppm < 80.0f) {
                smoke_alert_sent = false;
            }

            // 发送气体浓度到 P4 显示屏 (UART1)
            char send_buf[32];
            int len = snprintf(send_buf, sizeof(send_buf), "3#DATA:GAS=%d\r\n", (int)mq2_data.ppm);
            uart_write_bytes(UART1_PORT, send_buf, len);

            read_fail_count = 0;
        } else {
            read_fail_count++;
            ESP_LOGW(TAG, "[MQ-2] Read failed (%d times), error: %s", read_fail_count, esp_err_to_name(ret));

            // 连续失败超过5次，重置失败计数并继续
            if (read_fail_count > 5) {
                ESP_LOGE(TAG, "[MQ-2] Too many failures, resetting...");
                read_fail_count = 0;
            }
        }

        // MQ-2 读取间隔 2 秒
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

static void on_elevator_floor_change(int floor)
{
    char buf[32];
    int len = snprintf(buf, sizeof(buf), "3#DATA:FLOOR=%d\r\n", floor);
    uart_write_bytes(UART1_PORT, buf, len);
    ESP_LOGI(TAG, "[UART1] sent floor %d to P4", floor);
}

/* 延迟初始化音频，避免启动时堆竞争导致MQTT崩溃 */
static void audio_delayed_init_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(10000));
    if (sdcard_is_mounted()) {
        esp_err_t ret = audio_player_init();
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Audio player init failed (%s)", esp_err_to_name(ret));
        }
    }
    vTaskDelete(NULL);
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());

    /* Initialize SD card */
    esp_err_t sd_ret = sdcard_init();
    if (sd_ret != ESP_OK) {
        ESP_LOGW(TAG, "SD card init failed (%s), continuing without SD", esp_err_to_name(sd_ret));
    } else {
        sdcard_list_files(SD_MOUNT_POINT);
    }

    /* Initialize fan control GPIO */
    gpio_config_t fan_io = {
        .pin_bit_mask = (1ULL << FAN_GPIO_PIN),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&fan_io));
    gpio_set_level(FAN_GPIO_PIN, 0);  // Default LOW on boot
    ESP_LOGI(TAG, "Fan GPIO %d init OK, default LOW", FAN_GPIO_PIN);

    uart_setup(UART1_PORT, UART1_TX, UART1_RX, UART1_BAUD);
    uart_setup(UART2_PORT, UART2_TX, UART2_RX, UART2_BAUD);
    uart_write_bytes(UART2_PORT, "READY\r\n", 7);

    ESP_ERROR_CHECK(elevator_ctrl_init());
    elevator_set_floor_change_callback(on_elevator_floor_change);
    ESP_ERROR_CHECK(espnow_sender_init());

    xTaskCreate(uart2_rx_task, "uart2_rx", 4096, NULL, 5, NULL);
    xTaskCreate(uart1_rx_task, "uart1_rx", 4096, NULL, 5, NULL);

    /* Initialize DHT11 sensor */
    ESP_ERROR_CHECK(dht11_init(DHT11_GPIO_PIN));

    /* Create DHT11 read task */
    xTaskCreate(dht11_read_task, "dht11_read", 4096, NULL, 4, NULL);

    /* Initialize MQ-2 sensor */
    ESP_ERROR_CHECK(mq2_init());

    /* Create MQ-2 read task */
    xTaskCreate(mq2_read_task, "mq2_read", 4096, NULL, 4, NULL);

    /* Initialize OneNet MQTT connection */
    ESP_ERROR_CHECK(onenet_mqtt_init());

    /* 延迟10秒初始化音频，等MQTT/WiFi完全稳定 */
    xTaskCreate(audio_delayed_init_task, "audio_delay", 4096, NULL, 2, NULL);

    ESP_LOGI(TAG, "System ready.");
}
