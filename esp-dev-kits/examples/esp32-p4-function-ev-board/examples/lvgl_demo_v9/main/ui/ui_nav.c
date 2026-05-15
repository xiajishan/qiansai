/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ui_nav.h"
#include "ui_page_elevator.h"
#include "ui_page_device.h"
#include "ui_page_sensor.h"
#include "../cjk_font.h"

#define TAB_H   60

static lv_obj_t *s_screens[3];
static lv_obj_t *s_tab_btns[3];
static int       s_current_page = 0;
static int       s_screen_w = 1024;
static int       s_screen_h = 600;

/* ── Tab 按钮点击：切换到对应页面 ── */
static void tab_btn_cb(lv_event_t *e)
{
    int page = (int)(intptr_t)lv_event_get_user_data(e);
    ui_nav_switch_to(page);
}

/* ── 在某 screen 底部创建 tab 栏 ── */
static void create_tab_bar(lv_obj_t *screen, int active_idx)
{
    static const char *titles[] = { "电梯", "设备", "传感器" };
    int btn_w = s_screen_w / 3;

    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_set_size(bar, s_screen_w, TAB_H);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_pad_all(bar, 0, 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x2D2D3F), 0);

    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = lv_button_create(bar);
        lv_obj_set_size(btn, btn_w, TAB_H);
        lv_obj_align(btn, LV_ALIGN_LEFT_MID, i * btn_w, 0);
        lv_obj_set_style_radius(btn, 0, 0);
        lv_obj_add_event_cb(btn, tab_btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *label = lv_label_create(btn);
        lv_label_set_text(label, titles[i]);
        lv_obj_set_style_text_font(label, cjk_font_22(), 0);
        lv_obj_center(label);

        lv_obj_set_style_bg_color(btn,
            (i == active_idx) ? lv_color_hex(0x4A4A6A) : lv_color_hex(0x3A3A4A), 0);

        s_tab_btns[i] = btn;
    }
}

/* ── 更新 tab 按钮高亮状态 ── */
static void update_tab_active(int page)
{
    for (int i = 0; i < 3; i++) {
        if (s_tab_btns[i] == NULL) continue;
        lv_obj_set_style_bg_color(s_tab_btns[i],
            (i == page) ? lv_color_hex(0x4A4A6A) : lv_color_hex(0x3A3A4A), 0);
    }
}

/* ── 公开接口 ── */

void ui_nav_init(lv_display_t *disp)
{
    s_screen_w = lv_display_get_horizontal_resolution(disp);
    s_screen_h = lv_display_get_vertical_resolution(disp);

    for (int i = 0; i < 3; i++) {
        s_screens[i] = lv_obj_create(NULL);
        lv_obj_set_style_bg_color(s_screens[i], lv_color_hex(0x1A1A2E), 0);
        lv_obj_set_scrollbar_mode(s_screens[i], LV_SCROLLBAR_MODE_OFF);
    }

    create_tab_bar(s_screens[0], 0);
    create_tab_bar(s_screens[1], 1);
    create_tab_bar(s_screens[2], 2);

    ui_page_elevator_create(s_screens[0]);
    ui_page_device_create(s_screens[1]);
    ui_page_sensor_create(s_screens[2]);

    lv_screen_load(s_screens[0]);
    s_current_page = 0;
}

void ui_nav_switch_to(int page)
{
    if (page < 0 || page > 2 || page == s_current_page) return;
    s_current_page = page;
    update_tab_active(page);
    lv_screen_load(s_screens[page]);
}

lv_obj_t *ui_nav_get_screen(int page)
{
    if (page < 0 || page > 2) return NULL;
    return s_screens[page];
}
