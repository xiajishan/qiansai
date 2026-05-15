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
 * @brief 在指定 screen 上创建设备控制页面
 * @param screen  目标 screen 对象
 */
void ui_page_device_create(lv_obj_t *screen);

#ifdef __cplusplus
}
#endif
