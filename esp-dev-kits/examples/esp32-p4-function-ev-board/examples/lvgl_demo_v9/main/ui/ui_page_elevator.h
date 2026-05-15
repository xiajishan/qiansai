/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 在指定 screen 上创建电梯控制页面
 * @param screen  目标 screen 对象
 */
void ui_page_elevator_create(lv_obj_t *screen);

/**
 * @brief 更新当前楼层显示（1~4，0 表示未知）
 */
void ui_elevator_set_floor(uint8_t floor);

#ifdef __cplusplus
}
#endif
