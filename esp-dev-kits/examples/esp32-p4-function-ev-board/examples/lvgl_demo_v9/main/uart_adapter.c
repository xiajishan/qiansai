/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "uart_adapter.h"

#include <string.h>
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "uart_adapter";

#define UART_PORT           UART_NUM_1
#define UART_TX_PIN         GPIO_NUM_20
#define UART_RX_PIN         GPIO_NUM_21
#define UART_BAUD_RATE      115200
#define UART_RX_BUF_SIZE    1024
#define LINE_BUF_SIZE       256

static uart_recv_cb_t s_recv_cb = NULL;
static char           s_line_buf[LINE_BUF_SIZE];
static int            s_line_pos = 0;

esp_err_t uart_init(void)
{
    const uart_config_t uart_cfg = {
        .baud_rate = UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, UART_RX_BUF_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uart_cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN,
                                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    s_line_pos = 0;

    ESP_LOGI(TAG, "UART init: TX=GPIO%d RX=GPIO%d baud=%d",
             UART_TX_PIN, UART_RX_PIN, UART_BAUD_RATE);
    return ESP_OK;
}

esp_err_t uart_send_line(const char *line)
{
    int len = strlen(line);
    int sent = uart_write_bytes(UART_PORT, line, len);
    if (sent < 0) {
        ESP_LOGE(TAG, "TX failed: %d", sent);
        return ESP_FAIL;
    }
    uart_write_bytes(UART_PORT, "\n", 1);
    ESP_LOGD(TAG, "TX: %s", line);
    return ESP_OK;
}

void uart_register_recv_cb(uart_recv_cb_t cb)
{
    s_recv_cb = cb;
}

void uart_process_rx(void)
{
    uint8_t byte;
    int len;

    while ((len = uart_read_bytes(UART_PORT, &byte, 1, 0)) > 0) {
        if (byte == '\r') {
            continue;
        }

        if (byte == '\n') {
            s_line_buf[s_line_pos] = '\0';
            if (s_line_pos > 0 && s_recv_cb != NULL) {
                s_recv_cb(s_line_buf, s_line_pos);
            }
            s_line_pos = 0;
            continue;
        }

        if (s_line_pos < LINE_BUF_SIZE - 1) {
            s_line_buf[s_line_pos++] = (char)byte;
        }
    }
}
