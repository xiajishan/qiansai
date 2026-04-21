#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "i2c_bus.h"
#include "pca9685.h"
#include "nvs_flash.h"
#include "espnow_sender.h"
#include <string.h>

/* mimiclaw MAC — 烧录前先用 idf.py monitor 查看 mimiclaw 启动日志里的 MAC 地址，填在这里 */
static const uint8_t MIMICLAW_MAC[6] = {0xB4, 0x3A, 0x45, 0xA6, 0xB9, 0xD8};

static const char *TAG = "bridge";

/* UART2 — K230 side */
#define UART2_PORT  UART_NUM_2
#define UART2_TX    19
#define UART2_RX    20

/* UART1 — slave board side */
#define UART1_PORT  UART_NUM_1
#define UART1_TX    17
#define UART1_RX    18

#define BAUD        115200
#define BUF_SIZE    256

/* I2C / PCA9685 */
#define I2C_PORT    I2C_NUM_1
#define I2C_SDA     GPIO_NUM_5
#define I2C_SCL     GPIO_NUM_4
#define I2C_FREQ    400000

#define PCA_STACK   (4 * 1024)
#define PCA_PRIO    4

static void uart_setup(uart_port_t port, int tx, int rx)
{
    uart_config_t cfg = {
        .baud_rate  = BAUD,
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
    ESP_LOGI(TAG, "UART%d ready TX=%d RX=%d", port, tx, rx);
}

/* Task: receive from K230 via UART2, forward to slave via UART1 */
static void uart2_rx_task(void *arg)
{
    uint8_t buf[BUF_SIZE];
    static uint8_t count_1 = 0;  /* Counter for '1' characters */

    while (1) {
        int len = uart_read_bytes(UART2_PORT, buf, sizeof(buf) - 1, pdMS_TO_TICKS(20));
        if (len <= 0) continue;

        buf[len] = '\0';
        ESP_LOGI(TAG, "[UART2] rx %d bytes: [%s]", len, buf);

        for (int i = 0; i < len; i++) {
            if (buf[i] == '1') {
                count_1++;
                ESP_LOGI(TAG, "[UART2] received '1', count=%d/10", count_1);
                uart_write_bytes(UART2_PORT, "ACK\r\n", 5);

                /* Send '1' via ESP-NOW only when count reaches 10 */
                if (count_1 >= 3) {
                    uart_write_bytes(UART1_PORT, "1", 1);
                    ESP_LOGI(TAG, "[UART1] sent '1' to slave");
                    espnow_sender_send(MIMICLAW_MAC, (uint8_t *)"1", 1);
                    ESP_LOGI(TAG, "[ESPNOW] sent '1' to mimiclaw (count reached 10)");
                    uart_write_bytes(UART2_PORT, "SENT_1\r\n", 8);
                    count_1 = 0;  /* Reset counter */
                }
            } else if (buf[i] == '0') {
                /* Send '0' immediately via ESP-NOW */
                uart_write_bytes(UART1_PORT, "0", 1);
                ESP_LOGI(TAG, "[UART1] sent '0' to slave");
                espnow_sender_send(MIMICLAW_MAC, (uint8_t *)"0", 1);
                ESP_LOGI(TAG, "[ESPNOW] sent '0' to mimiclaw (immediate)");
                uart_write_bytes(UART2_PORT, "SENT_0\r\n", 8);
                count_1 = 0;  /* Reset '1' counter when '0' is received */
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
        /* TODO: handle slave responses here */
    }
}

static void pca9685_demo_task(void *arg)
{
    const uint16_t ticks[] = {
        SERVO_0_TICK,
        SERVO_45_TICK,
        SERVO_90_TICK,
        SERVO_135_TICK,
        SERVO_180_TICK,
    };

    while (1) {
        for (size_t i = 0; i < sizeof(ticks) / sizeof(ticks[0]); i++) {
            ESP_ERROR_CHECK(pca9685_set_servo_tick(I2C_PORT, PCA9685_DEFAULT_ADDR, 0, ticks[i]));
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        for (size_t i = 0; i < sizeof(ticks) / sizeof(ticks[0]); i++) {
            ESP_ERROR_CHECK(pca9685_set_servo_tick(I2C_PORT, PCA9685_DEFAULT_ADDR, 1, ticks[i]));
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());

    uart_setup(UART1_PORT, UART1_TX, UART1_RX);
    uart_setup(UART2_PORT, UART2_TX, UART2_RX);
    uart_write_bytes(UART2_PORT, "READY\r\n", 7);

    ESP_ERROR_CHECK(espnow_sender_init());

    /* I2C + PCA9685 init */
    ESP_ERROR_CHECK(i2c_bus_init(I2C_PORT, I2C_SDA, I2C_SCL, I2C_FREQ));

    uint8_t found[16] = {0};
    size_t found_num = 0;
    ESP_ERROR_CHECK(i2c_bus_scan(I2C_PORT, found, sizeof(found), &found_num));

    bool pca_found = false;
    for (size_t i = 0; i < found_num; i++) {
        ESP_LOGI(TAG, "[I2C] device at 0x%02X", found[i]);
        if (found[i] == PCA9685_DEFAULT_ADDR) pca_found = true;
    }

    if (pca_found) {
        ESP_ERROR_CHECK(pca9685_init(I2C_PORT, PCA9685_DEFAULT_ADDR, PCA9685_DEFAULT_FREQ));
        uint8_t mode1 = 0;
        ESP_ERROR_CHECK(pca9685_read_mode1(I2C_PORT, PCA9685_DEFAULT_ADDR, &mode1));
        ESP_LOGI(TAG, "[PCA9685] MODE1=0x%02X", mode1);
        xTaskCreate(pca9685_demo_task, "pca_demo", PCA_STACK, NULL, PCA_PRIO, NULL);
    } else {
        ESP_LOGW(TAG, "[PCA9685] not found, skipping");
    }

    xTaskCreate(uart2_rx_task, "uart2_rx", 4096, NULL, 5, NULL);
    xTaskCreate(uart1_rx_task, "uart1_rx", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "System ready.");
}
