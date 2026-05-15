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

#define UI_PAGE_ELEVATOR  0
#define UI_PAGE_DEVICE    1
#define UI_PAGE_SENSOR    2

/**
 * @brief 初始化导航框架：创建 3 个 screen 并加载第一个页面
 * @param disp  LVGL display 对象（用于获取分辨率）
 */
void ui_nav_init(lv_display_t *disp);

/**
 * @brief 切换到指定页面
 * @param page  UI_PAGE_ELEVATOR / UI_PAGE_DEVICE / UI_PAGE_SENSOR
 */
void ui_nav_switch_to(int page);

/**
 * @brief 获取指定页面的 screen 对象
 */
lv_obj_t *ui_nav_get_screen(int page);

#ifdef __cplusplus
}
#endif
