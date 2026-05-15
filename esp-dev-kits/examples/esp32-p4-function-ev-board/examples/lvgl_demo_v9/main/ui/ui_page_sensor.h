/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 在指定 screen 上创建传感器数据显示页面
 * @param screen  目标 screen 对象
 */
void ui_page_sensor_create(lv_obj_t *screen);

/**
 * @brief 更新传感器数据（值放大了 10 倍，方便 UI 格式化）
 */
void ui_sensor_set_temperature(int16_t temp);     /* 单位 0.1℃ */
void ui_sensor_set_humidity(uint16_t humidity);    /* 单位 0.1% */
void ui_sensor_set_gas(uint16_t gas);              /* 单位 ppm  */
void ui_sensor_set_elevator_floor(uint8_t floor);  /* 1~4       */

#ifdef __cplusplus
}
#endif
