#pragma once

#include "esp_err.h"

/*
 * UART1 Serial Communication Module for MIMIClaw
 *
 * GPIO选择原因：
 *   TX = GPIO4: 未被其他外设占用，远离UART0(GPIO43/44)
 *   RX = GPIO5: 同上，与TX相邻便于布线
 *
 * 功能：
 *   - 基本的UART1串口通信功能
 *   - 用于与外部设备进行数据收发
 */

#define UART_COMM_PORT      UART_NUM_1
#define UART_COMM_TX_PIN    4
#define UART_COMM_RX_PIN    5
#define UART_COMM_BAUD      115200

/**
 * Initialize UART1 and start the receive task.
 */
esp_err_t uart_comm_init(void);
