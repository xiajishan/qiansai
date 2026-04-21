/*
 * uart_comm.c — UART1 serial communication for MIMIClaw
 *
 * GPIO选择：TX=GPIO4, RX=GPIO5
 * 原因：远离UART0(GPIO43/44)，未被WiFi/SPI/I2C等外设占用
 *
 * 功能：
 *   - 基本的UART1串口通信功能
 *   - 用于与外部设备进行数据收发
 */

#include "uart/uart_comm.h"

#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "uart_comm";

#define UART_BUF_SIZE   256
#define UART_TASK_STACK (4 * 1024)
#define UART_TASK_PRIO  5

static void uart_comm_task(void *arg)
{
    uint8_t buf[UART_BUF_SIZE];

    ESP_LOGI(TAG, "[UART1] Task started, waiting for data on TX=%d RX=%d",
             UART_COMM_TX_PIN, UART_COMM_RX_PIN);

    while (1) {
        int len = uart_read_bytes(UART_COMM_PORT, buf, sizeof(buf) - 1,
                                  pdMS_TO_TICKS(100));
        if (len <= 0) continue;

        buf[len] = '\0';
        ESP_LOGI(TAG, "[UART1] Received %d byte(s): '%s'", len, (char *)buf);
    }
}

esp_err_t uart_comm_init(void)
{
    uart_config_t cfg = {
        .baud_rate  = UART_COMM_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
    };

    esp_err_t ret = uart_param_config(UART_COMM_PORT, &cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[UART1] param_config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = uart_set_pin(UART_COMM_PORT,
                       UART_COMM_TX_PIN, UART_COMM_RX_PIN,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[UART1] set_pin failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Pull up RX to avoid floating-pin noise when no device is connected */
    gpio_pullup_en(UART_COMM_RX_PIN);

    ret = uart_driver_install(UART_COMM_PORT, UART_BUF_SIZE * 2, 0, 0, NULL, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[UART1] driver_install failed: %s", esp_err_to_name(ret));
        return ret;
    }

    BaseType_t ok = xTaskCreate(uart_comm_task, "uart_comm",
                                UART_TASK_STACK, NULL,
                                UART_TASK_PRIO, NULL);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "[UART1] Task create failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "[UART1] Initialized: baud=%d TX=%d RX=%d",
             UART_COMM_BAUD, UART_COMM_TX_PIN, UART_COMM_RX_PIN);
    return ESP_OK;
}
