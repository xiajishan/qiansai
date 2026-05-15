/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "ui_page_sensor.h"
#include "../cjk_font.h"

static lv_obj_t *s_temp_label;
static lv_obj_t *s_hum_label;
static lv_obj_t *s_gas_label;
static lv_obj_t *s_floor_label;

/* ── 辅助：创建一行传感器数据 ── */
static void create_data_row(lv_obj_t *parent, const char *name,
                            lv_obj_t **out_val_label, int y)
{
    lv_display_t *disp = lv_display_get_default();
    int scr_w = lv_display_get_horizontal_resolution(disp);

    /* 容器 */
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_size(row, scr_w - 40, 64);
    lv_obj_set_pos(row, 20, y);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x252545), 0);
    lv_obj_set_style_radius(row, 12, 0);

    /* 名称标签 */
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, name);
    lv_obj_set_style_text_font(label, cjk_font_22(), 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0x9999AA), 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 20, 0);

    /* 数值标签 */
    *out_val_label = lv_label_create(row);
    lv_label_set_text(*out_val_label, "--");
    lv_obj_set_style_text_font(*out_val_label, cjk_font_22(), 0);
    lv_obj_set_style_text_color(*out_val_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(*out_val_label, LV_ALIGN_RIGHT_MID, -20, 0);
}

void ui_page_sensor_create(lv_obj_t *screen)
{
    /* 标题 */
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "传感器数据");
    lv_obj_set_style_text_font(title, cjk_font_22(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xCCCCDD), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 15);

    create_data_row(screen, "温度",   &s_temp_label,  80);
    create_data_row(screen, "湿度",   &s_hum_label,  160);
    create_data_row(screen, "气体",   &s_gas_label,  240);
    create_data_row(screen, "楼层",   &s_floor_label, 320);
}

/* ── 公开设置函数 ── */

void ui_sensor_set_temperature(int16_t temp)
{
    if (s_temp_label == NULL) return;
    lv_label_set_text_fmt(s_temp_label, "%.1f ℃", temp / 10.0f);
}

void ui_sensor_set_humidity(uint16_t humidity)
{
    if (s_hum_label == NULL) return;
    lv_label_set_text_fmt(s_hum_label, "%.1f %%", humidity / 10.0f);
}

void ui_sensor_set_gas(uint16_t gas)
{
    if (s_gas_label == NULL) return;
    lv_label_set_text_fmt(s_gas_label, "%u ppm", gas);
}

void ui_sensor_set_elevator_floor(uint8_t floor)
{
    if (s_floor_label == NULL) return;
    if (floor >= 1 && floor <= 4) {
        lv_label_set_text_fmt(s_floor_label, "%d", floor);
    } else {
        lv_label_set_text(s_floor_label, "--");
    }
}
