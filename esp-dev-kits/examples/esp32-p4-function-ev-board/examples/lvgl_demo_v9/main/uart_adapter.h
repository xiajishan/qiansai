/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 收到一行文本时的回调（在 LVGL 定时器上下文中调用）
 * @param line  以 '\0' 结尾的行内容（不含换行符）
 * @param len   行长度
 */
typedef void (*uart_recv_cb_t)(const char *line, int len);

/**
 * @brief 初始化 UART（GPIO20=TX, GPIO21=RX, 115200-8N1）
 * @return ESP_OK 成功
 */
esp_err_t uart_init(void);

/**
 * @brief 通过 UART 发送一行文本（自动追加 '\n'）
 * @param line  要发送的文本（以 '\0' 结尾）
 * @return ESP_OK 成功
 */
esp_err_t uart_send_line(const char *line);

/**
 * @brief 注册收到行数据的回调
 */
void uart_register_recv_cb(uart_recv_cb_t cb);

/**
 * @brief 处理收到的 UART 数据（应由 LVGL 定时器周期性调用，如每 50ms）
 *
 * 从 UART 接收环形缓冲区读取字节，遇 '\n' 触发回调。
 */
void uart_process_rx(void);

#ifdef __cplusplus
}
#endif
