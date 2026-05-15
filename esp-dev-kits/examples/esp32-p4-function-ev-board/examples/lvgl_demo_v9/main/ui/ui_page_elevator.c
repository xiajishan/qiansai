/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ui_page_elevator.h"
#include "../cjk_font.h"
#include "../protocol.h"
#include "../uart_adapter.h"
#include "esp_log.h"
#include <stdio.h>

static const char *TAG = "ui_elevator";

#define BTN_W   200
#define BTN_H   140
#define BTN_GAP 40

static lv_obj_t *s_floor_label;

/* ── 楼层按钮点击 ── */
static void floor_btn_cb(lv_event_t *e)
{
    int floor = (int)(intptr_t)lv_event_get_user_data(e);
    char line[32];
    snprintf(line, sizeof(line), "CMD:" PCMD_FLOOR "=%d", floor);
    uart_send_line(line);
    ESP_LOGI(TAG, "Sent: %s", line);
}

/* ── 报警按钮点击 ── */
static void alarm_btn_cb(lv_event_t *e)
{
    (void)e;
    uart_send_line("CMD:" PCMD_ALARM);
    ESP_LOGI(TAG, "Sent alarm");
}

void ui_page_elevator_create(lv_obj_t *screen)
{
    lv_display_t *disp = lv_display_get_default();
    int scr_w = lv_display_get_horizontal_resolution(disp);
    int content_h = lv_display_get_vertical_resolution(disp) - 60;

    int grid_w = BTN_W * 2 + BTN_GAP;
    int grid_h = BTN_H * 2 + BTN_GAP;
    int start_x = (scr_w - grid_w) / 2;
    int start_y = (content_h - grid_h) / 2 + 20;

    /* 标题 */
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "电梯控制");
    lv_obj_set_style_text_font(title, cjk_font_22(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xCCCCDD), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 15);

    /* 当前楼层指示 */
    s_floor_label = lv_label_create(screen);
    lv_label_set_text(s_floor_label, "楼层: --");
    lv_obj_set_style_text_font(s_floor_label, cjk_font_22(), 0);
    lv_obj_set_style_text_color(s_floor_label, lv_color_hex(0x888899), 0);
    lv_obj_align(s_floor_label, LV_ALIGN_TOP_RIGHT, -20, 20);

    /* 4 个楼层按钮 2x2 */
    static const char *names[] = { "1层", "2层", "3层", "4层" };
    static const uint32_t colors[] = {
        0x3366CC, 0x3366CC,
        0x33AA55, 0x33AA55,
    };

    for (int i = 0; i < 4; i++) {
        int col = i % 2;
        int row = i / 2;
        int x = start_x + col * (BTN_W + BTN_GAP);
        int y = start_y + row * (BTN_H + BTN_GAP);

        lv_obj_t *btn = lv_button_create(screen);
        lv_obj_set_size(btn, BTN_W, BTN_H);
        lv_obj_set_pos(btn, x, y);
        lv_obj_set_style_radius(btn, 16, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(colors[i]), 0);
        lv_obj_add_event_cb(btn, floor_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)(i + 1));

        lv_obj_t *label = lv_label_create(btn);
        lv_label_set_text(label, names[i]);
        lv_obj_set_style_text_font(label, cjk_font_22(), 0);
        lv_obj_center(label);
    }

    /* 报警按钮 */
    lv_obj_t *alarm_btn = lv_button_create(screen);
    lv_obj_set_size(alarm_btn, 220, 56);
    lv_obj_align(alarm_btn, LV_ALIGN_BOTTOM_MID, 0, -80);
    lv_obj_set_style_radius(alarm_btn, 12, 0);
    lv_obj_set_style_bg_color(alarm_btn, lv_color_hex(0xCC3333), 0);
    lv_obj_add_event_cb(alarm_btn, alarm_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *alabel = lv_label_create(alarm_btn);
    lv_label_set_text(alabel, "报警");
    lv_obj_set_style_text_font(alabel, cjk_font_22(), 0);
    lv_obj_center(alabel);
}

void ui_elevator_set_floor(uint8_t floor)
{
    if (s_floor_label == NULL) return;
    if (floor >= 1 && floor <= 4) {
        lv_label_set_text_fmt(s_floor_label, "楼层: %d", floor);
    } else {
        lv_label_set_text(s_floor_label, "楼层: --");
    }
}
