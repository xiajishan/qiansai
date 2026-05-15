/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ui_page_device.h"
#include "../cjk_font.h"
#include "../protocol.h"
#include "../uart_adapter.h"
#include "esp_log.h"
#include <stdio.h>

static const char *TAG = "ui_device";

/* ── 风扇开关值变化 ── */
static void fan_switch_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    uint8_t val = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0;
    char line[32];
    snprintf(line, sizeof(line), "CMD:" PCMD_FAN "=%u", val);
    uart_send_line(line);
    ESP_LOGI(TAG, "风扇: %s", val ? "开" : "关");
}

/* ── 灯光开关值变化 ── */
static void light_switch_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    uint8_t val = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0;
    char line[32];
    snprintf(line, sizeof(line), "CMD:" PCMD_LIGHT "=%u", val);
    uart_send_line(line);
    ESP_LOGI(TAG, "灯光: %s", val ? "开" : "关");
}

/* ── 辅助：创建一行开关 ── */
static void create_switch_row(lv_obj_t *parent, const char *text,
                              lv_event_cb_t cb, int y)
{
    lv_display_t *disp = lv_display_get_default();
    int scr_w = lv_display_get_horizontal_resolution(disp);

    /* 容器 */
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_size(row, scr_w - 40, 70);
    lv_obj_set_pos(row, 20, y);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x252545), 0);
    lv_obj_set_style_radius(row, 12, 0);

    /* 标签 */
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, cjk_font_22(), 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 20, 0);

    /* 开关 */
    lv_obj_t *sw = lv_switch_create(row);
    lv_obj_set_size(sw, 70, 36);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, -20, 0);
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, NULL);
}

void ui_page_device_create(lv_obj_t *screen)
{
    /* 标题 */
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "设备控制");
    lv_obj_set_style_text_font(title, cjk_font_22(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xCCCCDD), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 15);

    /* 风扇开关行 */
    create_switch_row(screen, "风扇", fan_switch_cb, 80);

    /* 灯光开关行 */
    create_switch_row(screen, "灯光", light_switch_cb, 170);
}
