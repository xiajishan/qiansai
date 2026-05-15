/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_lv_adapter.h"
#include "lvgl.h"
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "lvgl_adapter_init.h"
#include "protocol.h"
#include "uart_adapter.h"
#include "ui/ui_nav.h"
#include "ui/ui_page_elevator.h"
#include "ui/ui_page_sensor.h"
#include <string.h>
#include <stdio.h>
#include <assert.h>

static const char *TAG = "main";

/* ── UART 收到一行文本时的回调（LVGL 定时器上下文，可安全操作 UI） ── */
static void on_uart_recv(const char *line, int len)
{
    ESP_LOGI(TAG, "RX: %s", line);

    char    type[8] = "";
    char    key[16] = "";
    float   val = 0.0f;
    int     has_val = 0;

    /* 尝试解析 TYPE:KEY=VALUE */
    if (sscanf(line, "%7[^:]:%15[^=]=%f", type, key, &val) == 3) {
        has_val = 1;
    } else if (sscanf(line, "%7[^:]:%15s", type, key) == 2) {
        has_val = 0;
    } else {
        ESP_LOGW(TAG, "Invalid line format: %s", line);
        return;
    }

    /* ── 数据方向：ESP32-S3 → ESP32-P4 ── */
    if (strcmp(type, PTYPE_DATA) == 0) {
        if (strcmp(key, PDATA_TEMP) == 0 && has_val) {
            ui_sensor_set_temperature((int16_t)(val * 10));
        } else if (strcmp(key, PDATA_HUM) == 0 && has_val) {
            ui_sensor_set_humidity((uint16_t)(val * 10));
        } else if (strcmp(key, PDATA_GAS) == 0 && has_val) {
            ui_sensor_set_gas((uint16_t)val);
        } else if (strcmp(key, PDATA_FLOOR) == 0 && has_val) {
            int floor = (int)val;
            ui_elevator_set_floor((uint8_t)floor);
            ui_sensor_set_elevator_floor((uint8_t)floor);
        } else {
            ESP_LOGW(TAG, "Unknown DATA key: %s", key);
        }
        return;
    }

    ESP_LOGW(TAG, "Unknown type: %s", type);
}

/* ── LVGL 定时器：周期性读取 UART 数据 ── */
static void uart_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    uart_process_rx();
}

void app_main(void)
{
    /* NVS 初始化 */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* LVGL 初始化 */
    bsp_display_cfg_t cfg = {
        .hw_cfg = {
            .hdmi_resolution = BSP_HDMI_RES_NONE,
            .dsi_bus = {
                .lane_bit_rate_mbps = BSP_LCD_MIPI_DSI_LANE_BITRATE_MBPS,
            },
        },
    };
    lv_display_t *disp = lvgl_adapter_init(&cfg);
    assert(disp != NULL && "Failed to init LVGL adapter");
    bsp_display_backlight_on();

    /* UART 初始化 */
    ESP_ERROR_CHECK(uart_init());
    uart_register_recv_cb(on_uart_recv);

    /* 创建 UI */
    ESP_ERROR_CHECK(esp_lv_adapter_lock(-1));
    ui_nav_init(disp);

    /* 每 50ms 轮询 UART */
    lv_timer_create(uart_timer_cb, 50, NULL);

    esp_lv_adapter_unlock();

    ESP_LOGI(TAG, "Init done. UART: TX=GPIO20 RX=GPIO21 115200");
}
