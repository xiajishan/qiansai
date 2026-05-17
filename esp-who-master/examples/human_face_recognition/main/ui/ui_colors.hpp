#pragma once
#include "lvgl.h"

// Custom fonts from who_lvgl_utils
LV_FONT_DECLARE(montserrat_bold_20);
LV_FONT_DECLARE(montserrat_bold_26);

namespace ui {

// ============ Color Palette ============
#define UI_CYAN         lv_color_hex(0x00e5ff)
#define UI_CYAN_GLOW    lv_color_hex(0x003344)
#define UI_BG           lv_color_hex(0x030811)
#define UI_PURPLE       lv_color_hex(0xb829ff)
#define UI_RED          lv_color_hex(0xff003c)
#define UI_RED_GLOW     lv_color_hex(0x330011)
#define UI_TEXT_MAIN    lv_color_hex(0xe0f7fa)
#define UI_TEXT_DARK    lv_color_hex(0x4dd0e1)
#define UI_BORDER       lv_color_hex(0x004455)

// Available fonts:
//   lv_font_montserrat_14  (builtin, compiled in Kconfig)
//   montserrat_bold_20     (custom, from who_lvgl_utils)
//   montserrat_bold_26     (custom, from who_lvgl_utils)
#define UI_FONT_SMALL   (&lv_font_montserrat_14)
#define UI_FONT_MED     (&montserrat_bold_20)
#define UI_FONT_LARGE   (&montserrat_bold_26)

// ============ Shared Styles ============

// Panel style: dark bg, cyan border, no padding
inline void style_init_panel(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_pad_all(s, 0);
    lv_style_set_border_width(s, 1);
    lv_style_set_border_color(s, UI_BORDER);
    lv_style_set_bg_color(s, UI_CYAN_GLOW);
    lv_style_set_bg_opa(s, LV_OPA_10);
    lv_style_set_radius(s, 10);
}

// Control button style (2x2 grid items)
inline void style_init_ctrl_btn(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_pad_all(s, 8);
    lv_style_set_border_width(s, 1);
    lv_style_set_border_color(s, UI_BORDER);
    lv_style_set_bg_color(s, lv_color_black());
    lv_style_set_bg_opa(s, LV_OPA_50);
    lv_style_set_radius(s, 8);
    lv_style_set_text_color(s, UI_TEXT_MAIN);
}

// Floor button style
inline void style_init_floor_btn(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_pad_all(s, 0);
    lv_style_set_border_width(s, 1);
    lv_style_set_border_color(s, UI_BORDER);
    lv_style_set_bg_opa(s, LV_OPA_TRANSP);
    lv_style_set_radius(s, 8);
    lv_style_set_text_color(s, UI_TEXT_MAIN);
    lv_style_set_text_font(s, UI_FONT_LARGE);
}

// Active floor button style (cyan fill)
inline void style_init_floor_btn_active(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_bg_color(s, UI_CYAN);
    lv_style_set_bg_opa(s, LV_OPA_COVER);
    lv_style_set_border_color(s, UI_CYAN);
    lv_style_set_text_color(s, lv_color_black());
    lv_style_set_shadow_color(s, UI_CYAN);
    lv_style_set_shadow_width(s, 30);
    lv_style_set_shadow_opa(s, LV_OPA_60);
}

// Alarm button (red)
inline void style_init_alarm_btn(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_pad_all(s, 8);
    lv_style_set_border_width(s, 1);
    lv_style_set_border_color(s, lv_color_hex(0x660011));
    lv_style_set_bg_color(s, lv_color_black());
    lv_style_set_bg_opa(s, LV_OPA_50);
    lv_style_set_radius(s, 8);
    lv_style_set_text_color(s, UI_RED);
}

// Title text style
inline void style_init_title(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_text_color(s, UI_TEXT_DARK);
    lv_style_set_text_font(s, UI_FONT_SMALL);
    lv_style_set_text_letter_space(s, 16);
}

// Status text - large cyan glowing
inline void style_init_status_text(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_text_color(s, UI_CYAN);
    lv_style_set_text_font(s, UI_FONT_LARGE);
}

// Cabin style - elevator car
inline void style_init_cabin(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_border_width(s, 2);
    lv_style_set_border_color(s, UI_CYAN);
    lv_style_set_bg_color(s, UI_CYAN);
    lv_style_set_bg_opa(s, LV_OPA_10);
    lv_style_set_radius(s, 4);
}

// Progress bar background
inline void style_init_bar_bg(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_bg_color(s, UI_CYAN);
    lv_style_set_bg_opa(s, LV_OPA_10);
    lv_style_set_radius(s, 5);
    lv_style_set_border_width(s, 0);
    lv_style_set_pad_all(s, 0);
}

// Progress bar indicator
inline void style_init_bar_indicator(lv_style_t *s, lv_color_t color) {
    lv_style_init(s);
    lv_style_set_bg_color(s, color);
    lv_style_set_bg_opa(s, LV_OPA_COVER);
    lv_style_set_radius(s, 5);
}

// Chart series style
inline void style_init_chart_series(lv_style_t *s, lv_color_t color) {
    lv_style_init(s);
    lv_style_set_line_color(s, color);
    lv_style_set_line_width(s, 2);
    lv_style_set_line_opa(s, LV_OPA_COVER);
}

// Boot terminal log text
inline void style_init_boot_log(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_text_color(s, UI_TEXT_MAIN);
    lv_style_set_text_font(s, UI_FONT_SMALL);
}

// Boot chip text "9th"
inline void style_init_chip_text(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_text_color(s, UI_CYAN);
    lv_style_set_text_font(s, UI_FONT_LARGE);
}

// Boot slogan EN style
inline void style_init_slogan_en(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_text_color(s, UI_TEXT_DARK);
    lv_style_set_text_font(s, UI_FONT_MED);
}

// Back button style
inline void style_init_back_btn(lv_style_t *s) {
    lv_style_init(s);
    lv_style_set_pad_all(s, 8);
    lv_style_set_bg_color(s, lv_color_black());
    lv_style_set_bg_opa(s, LV_OPA_70);
    lv_style_set_border_width(s, 1);
    lv_style_set_border_color(s, UI_CYAN);
    lv_style_set_radius(s, 8);
    lv_style_set_text_color(s, UI_CYAN);
    lv_style_set_text_font(s, UI_FONT_MED);
}

} // namespace ui
