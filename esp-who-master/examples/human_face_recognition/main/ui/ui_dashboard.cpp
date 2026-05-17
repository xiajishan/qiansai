#include "ui_dashboard.hpp"
#include "ui_colors.hpp"
#include "bsp/esp-bsp.h"
#include <cstdio>
#include <cstdlib>

namespace ui {

// Cabin y positions for each floor (relative to shaft area, y=0 at top)
// Cabin y for each floor (relative to shaft inner area). F1=bottom, F4=top.
// shaft_h increased to 360: shaft_inner=320, cabin=60, travel_range=240, pad=10
static const int FLOOR_Y[4] = { 250, 170, 90, 10 };

static void anim_y_cb_wrapper(void *obj, int32_t v) {
    lv_obj_set_y((lv_obj_t*)obj, v);
}

UIDashboard::UIDashboard(std::function<void()> on_face_id_click)
    : m_screen(nullptr), m_chart_timer(nullptr), m_env_timer(nullptr),
      m_current_floor(0), m_target_floor(0), m_is_moving(false),
      m_on_face_id_click(on_face_id_click)
{
    m_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(m_screen, UI_BG, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_screen, 0, LV_PART_MAIN);
    lv_obj_set_size(m_screen, 1024, 600);

    int pad = 15;
    int gap = 15;

    int left_w = 220;
    int right_w = 260;
    int center_w = 1024 - 2 * pad - 2 * gap - left_w - right_w;
    int panel_h = 600 - 2 * pad;

    createLeftPanel(pad, pad, left_w, panel_h);
    createCenterPanel(pad + left_w + gap, pad, center_w, panel_h);
    createRightPanel(pad + left_w + gap + center_w + gap, pad, right_w, panel_h);
}

void UIDashboard::createLeftPanel(int x, int y, int w, int h)
{
    // Panel container
    lv_obj_t *panel = lv_obj_create(m_screen);
    lv_obj_set_pos(panel, x, y);
    lv_obj_set_size(panel, w, h);
    lv_obj_set_style_bg_color(panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(panel, 15, LV_PART_MAIN);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    // SYS STATUS title
    lv_obj_t *title1 = lv_label_create(panel);
    lv_label_set_text(title1, "SYS STATUS");
    lv_obj_set_style_text_color(title1, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(title1, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(title1, LV_ALIGN_TOP_LEFT, 0, 0);

    // Status text "STANDBY"
    m_status_label = lv_label_create(panel);
    lv_label_set_text(m_status_label, "STANDBY");
    lv_obj_set_style_text_color(m_status_label, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_status_label, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_align(m_status_label, LV_ALIGN_TOP_LEFT, 0, 30);

    // FLOOR SELECT title
    lv_obj_t *title2 = lv_label_create(panel);
    lv_label_set_text(title2, "FLOOR SELECT");
    lv_obj_set_style_text_color(title2, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(title2, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(title2, LV_ALIGN_TOP_LEFT, 0, 110);

    // F1-F4 buttons (F4 at top since top floor)
    const char *floor_names[] = { "F4", "F3", "F2", "F1" };
    int btn_h = (h - 140 - 4 * 10) / 4; // remaining space divided into 4

    for (int i = 0; i < 4; i++) {
        m_floor_btns[i] = lv_button_create(panel);
        lv_obj_set_size(m_floor_btns[i], w - 30, btn_h);
        lv_obj_set_style_bg_opa(m_floor_btns[i], LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(m_floor_btns[i], 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(m_floor_btns[i], UI_BORDER, LV_PART_MAIN);
        lv_obj_set_style_radius(m_floor_btns[i], 8, LV_PART_MAIN);
        lv_obj_set_style_text_color(m_floor_btns[i], UI_TEXT_MAIN, LV_PART_MAIN);
        lv_obj_set_style_text_font(m_floor_btns[i], UI_FONT_LARGE, LV_PART_MAIN);
        lv_obj_align(m_floor_btns[i], LV_ALIGN_TOP_LEFT, 0, 140 + i * (btn_h + 10));

        lv_obj_t *btn_label = lv_label_create(m_floor_btns[i]);
        lv_label_set_text(btn_label, floor_names[i]);
        lv_obj_center(btn_label);

        lv_obj_add_event_cb(m_floor_btns[i], floorBtnHandler, LV_EVENT_CLICKED, this);
    }

    // F1 active by default
    {
        int f1_idx = 3;
        lv_obj_set_style_bg_color(m_floor_btns[f1_idx], UI_CYAN, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(m_floor_btns[f1_idx], LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(m_floor_btns[f1_idx], UI_CYAN, LV_PART_MAIN);
        lv_obj_t *btn_label = lv_obj_get_child(m_floor_btns[f1_idx], 0);
        lv_obj_set_style_text_color(btn_label, lv_color_black(), LV_PART_MAIN);
    }
}

void UIDashboard::createCenterPanel(int x, int y, int w, int h)
{
    int shaft_h = 360;
    int gap = 15;
    int chart_h = h - shaft_h - gap;

    // === Shaft Container ===
    lv_obj_t *shaft_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(shaft_panel, x, y);
    lv_obj_set_size(shaft_panel, w, shaft_h);
    lv_obj_set_style_bg_color(shaft_panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(shaft_panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(shaft_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(shaft_panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(shaft_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(shaft_panel, 0, LV_PART_MAIN);
    lv_obj_clear_flag(shaft_panel, LV_OBJ_FLAG_SCROLLABLE); // FIX: prevent touch drag

    // Title
    lv_obj_t *shaft_title = lv_label_create(shaft_panel);
    lv_label_set_text(shaft_title, "MAIN SHAFT HUD");
    lv_obj_set_style_text_color(shaft_title, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(shaft_title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(shaft_title, 15, 15);

    // Cyber shaft vertical area
    int shaft_area_w = 140;
    int shaft_area_x = (w - shaft_area_w) / 2;
    int shaft_area_y = 30;
    int shaft_area_h = shaft_h - 40;

    // Left dashed line
    lv_obj_t *line_l = lv_line_create(shaft_panel);
    lv_obj_clear_flag(line_l, LV_OBJ_FLAG_SCROLLABLE);
    lv_point_precise_t pts_l[] = {{(lv_value_precise_t)shaft_area_x, (lv_value_precise_t)shaft_area_y},
                                   {(lv_value_precise_t)shaft_area_x, (lv_value_precise_t)(shaft_area_y + shaft_area_h)}};
    lv_line_set_points(line_l, pts_l, 2);
    lv_obj_set_style_line_color(line_l, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_line_width(line_l, 2, LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(line_l, 6, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(line_l, 6, LV_PART_MAIN);

    // Right dashed line
    lv_obj_t *line_r = lv_line_create(shaft_panel);
    lv_obj_clear_flag(line_r, LV_OBJ_FLAG_SCROLLABLE);
    lv_point_precise_t pts_r[] = {{(lv_value_precise_t)(shaft_area_x + shaft_area_w), (lv_value_precise_t)shaft_area_y},
                                   {(lv_value_precise_t)(shaft_area_x + shaft_area_w), (lv_value_precise_t)(shaft_area_y + shaft_area_h)}};
    lv_line_set_points(line_r, pts_r, 2);
    lv_obj_set_style_line_color(line_r, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_line_width(line_r, 2, LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(line_r, 6, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(line_r, 6, LV_PART_MAIN);

    // Floor markers — aligned with cabin y positions (FLOOR_Y + cabin_center)
    const char *marks[] = {"F1", "F2", "F3", "F4"};
    for (int i = 0; i < 4; i++) {
        // FLOOR_Y[i] = cabin top y. Marker at cabin center = cabin_y + cabin_h/2
        int marker_y = FLOOR_Y[i] + 60/2; // cabin_h=60, center at +30

        // Connecting dash from shaft edge to marker
        lv_obj_t *dash = lv_line_create(shaft_panel);
        lv_obj_clear_flag(dash, LV_OBJ_FLAG_SCROLLABLE);
        lv_point_precise_t dp[] = {{(lv_value_precise_t)(shaft_area_x - 30), (lv_value_precise_t)marker_y},
                                     {(lv_value_precise_t)shaft_area_x, (lv_value_precise_t)marker_y}};
        lv_line_set_points(dash, dp, 2);
        lv_obj_set_style_line_color(dash, UI_BORDER, LV_PART_MAIN);
        lv_obj_set_style_line_width(dash, 1, LV_PART_MAIN);

        // Floor label to left of dash
        lv_obj_t *mark = lv_label_create(shaft_panel);
        lv_label_set_text(mark, marks[3-i]); // i=0=F4(top), i=3=F1(bottom)
        lv_obj_set_style_text_color(mark, UI_TEXT_DARK, LV_PART_MAIN);
        lv_obj_set_style_text_font(mark, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(mark, LV_ALIGN_RIGHT_MID, shaft_area_x - 35, marker_y - shaft_area_y);
    }

    // Cabin (elevator car)
    int cabin_w = 90;
    int cabin_h = 60;
    int cabin_x = shaft_area_x + (shaft_area_w - cabin_w) / 2;

    m_cabin = lv_obj_create(shaft_panel);
    lv_obj_set_size(m_cabin, cabin_w, cabin_h);
    lv_obj_set_pos(m_cabin, cabin_x, FLOOR_Y[0]);
    lv_obj_set_style_bg_color(m_cabin, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_cabin, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_cabin, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_cabin, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_radius(m_cabin, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_cabin, 0, LV_PART_MAIN);

    // Cabin floor number
    m_cabin_floor_text = lv_label_create(m_cabin);
    lv_label_set_text(m_cabin_floor_text, "1");
    lv_obj_set_style_text_color(m_cabin_floor_text, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(m_cabin_floor_text, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_center(m_cabin_floor_text);

    // Direction indicator (hidden initially)
    m_dir_container = lv_obj_create(shaft_panel);
    lv_obj_set_size(m_dir_container, 60, 80);
    lv_obj_set_pos(m_dir_container, shaft_area_x + shaft_area_w + 20, shaft_area_y + shaft_area_h/2 - 40);
    lv_obj_set_style_bg_opa(m_dir_container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_dir_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_dir_container, 0, LV_PART_MAIN);
    lv_obj_add_flag(m_dir_container, LV_OBJ_FLAG_HIDDEN);

    m_dir_arrow = lv_label_create(m_dir_container);
    lv_label_set_text(m_dir_arrow, LV_SYMBOL_UP);
    lv_obj_set_style_text_color(m_dir_arrow, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_dir_arrow, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_align(m_dir_arrow, LV_ALIGN_TOP_MID, 0, 0);

    m_dir_speed = lv_label_create(m_dir_container);
    lv_label_set_text(m_dir_speed, "1.5m/s");
    lv_obj_set_style_text_color(m_dir_speed, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_dir_speed, UI_FONT_SMALL, LV_PART_MAIN);
    lv_obj_align(m_dir_speed, LV_ALIGN_BOTTOM_MID, 0, 0);

    // === Chart Container ===
    lv_obj_t *chart_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(chart_panel, x, y + shaft_h + gap);
    lv_obj_set_size(chart_panel, w, chart_h);
    lv_obj_set_style_bg_color(chart_panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(chart_panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(chart_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(chart_panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(chart_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(chart_panel, 15, LV_PART_MAIN);
    lv_obj_clear_flag(chart_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *chart_title = lv_label_create(chart_panel);
    lv_label_set_text(chart_title, "MOTOR TELEMETRY");
    lv_obj_set_style_text_color(chart_title, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(chart_title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(chart_title, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *chart_sub = lv_label_create(chart_panel);
    lv_label_set_text(chart_sub, "Live Data");
    lv_obj_set_style_text_color(chart_sub, UI_PURPLE, LV_PART_MAIN);
    lv_obj_set_style_text_font(chart_sub, UI_FONT_SMALL, LV_PART_MAIN);
    lv_obj_align(chart_sub, LV_ALIGN_TOP_RIGHT, 0, 0);

    // Security level bars
    lv_obj_t *sec_container = lv_obj_create(chart_panel);
    lv_obj_set_size(sec_container, 70, 20);
    lv_obj_set_style_bg_opa(sec_container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(sec_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(sec_container, 0, LV_PART_MAIN);
    lv_obj_align(sec_container, LV_ALIGN_TOP_RIGHT, -80, 0);

    for (int i = 0; i < 5; i++) {
        lv_obj_t *bar = lv_obj_create(sec_container);
        lv_obj_set_size(bar, 8, 20);
        lv_obj_set_pos(bar, i * 12, 0);
        lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(bar, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
        if (i < 4) {
            lv_obj_set_style_bg_color(bar, UI_CYAN, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(bar, UI_CYAN, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(bar, LV_OPA_20, LV_PART_MAIN);
        }
    }

    // Chart
    m_chart = (lv_chart_t*)lv_chart_create(chart_panel);
    lv_obj_set_size((lv_obj_t*)m_chart, w - 50, chart_h - 60);
    lv_obj_align((lv_obj_t*)m_chart, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa((lv_obj_t*)m_chart, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width((lv_obj_t*)m_chart, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all((lv_obj_t*)m_chart, 0, LV_PART_MAIN);

    lv_chart_set_type((lv_obj_t*)m_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count((lv_obj_t*)m_chart, 50);
    lv_chart_set_update_mode((lv_obj_t*)m_chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_range((lv_obj_t*)m_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);

    m_chart_series = lv_chart_add_series((lv_obj_t*)m_chart, UI_CYAN, LV_CHART_AXIS_PRIMARY_Y);

    // No grid lines — keep it clean
    lv_chart_set_div_line_count((lv_obj_t*)m_chart, 0, 0);
}

void UIDashboard::createRightPanel(int x, int y, int w, int h)
{
    int env_h = 260;
    int ctrl_h = h - env_h - 15;

    // === Environment Panel ===
    lv_obj_t *env_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(env_panel, x, y);
    lv_obj_set_size(env_panel, w, env_h);
    lv_obj_set_style_bg_color(env_panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(env_panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(env_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(env_panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(env_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(env_panel, 15, LV_PART_MAIN);
    lv_obj_clear_flag(env_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *env_title = lv_label_create(env_panel);
    lv_label_set_text(env_title, "ENVIRONMENT");
    lv_obj_set_style_text_color(env_title, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(env_title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(env_title, LV_ALIGN_TOP_LEFT, 0, 0);

    // Helper: create env item
    auto create_env_item = [&](const char *name, const char *unit, int item_y,
                                lv_obj_t **bar_out, lv_obj_t **val_out) {
        lv_obj_t *header_name = lv_label_create(env_panel);
        lv_label_set_text(header_name, name);
        lv_obj_set_style_text_color(header_name, UI_TEXT_MAIN, LV_PART_MAIN);
        lv_obj_set_style_text_font(header_name, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(header_name, LV_ALIGN_TOP_LEFT, 0, item_y);

        *val_out = lv_label_create(env_panel);
        lv_label_set_text(*val_out, "0");
        lv_obj_set_style_text_color(*val_out, UI_CYAN, LV_PART_MAIN);
        lv_obj_set_style_text_font(*val_out, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(*val_out, LV_ALIGN_TOP_RIGHT, 0, item_y);

        *bar_out = lv_bar_create(env_panel);
        lv_obj_set_size(*bar_out, w - 30, 10);
        lv_obj_align(*bar_out, LV_ALIGN_TOP_LEFT, 0, item_y + 25);
        lv_obj_set_style_bg_color(*bar_out, UI_CYAN, LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(*bar_out, LV_OPA_10, LV_PART_MAIN);
        lv_obj_set_style_radius(*bar_out, 5, LV_PART_MAIN);
        lv_bar_set_range(*bar_out, 0, 100);
        lv_bar_set_value(*bar_out, 0, LV_ANIM_OFF);
    };

    create_env_item("TEMP (CABIN)", "", 35, &m_temp_bar, &m_temp_val);
    create_env_item("HUMIDITY", "", 100, &m_hum_bar, &m_hum_val);
    create_env_item("AIR QUALITY (VOC)", "", 165, &m_gas_bar, &m_gas_val);

    // Set gas bar to yellow-red gradient (approximate with solid color)
    lv_obj_set_style_bg_color(m_gas_bar, lv_color_hex(0xffcc00), LV_PART_INDICATOR);

    // === Control Panel (2x2 grid) ===
    lv_obj_t *ctrl_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(ctrl_panel, x, y + env_h + 15);
    lv_obj_set_size(ctrl_panel, w, ctrl_h);
    lv_obj_set_style_bg_opa(ctrl_panel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ctrl_panel, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ctrl_panel, 0, LV_PART_MAIN);

    struct { const char *label; const char *icon; bool is_alarm; } btns[] = {
        {"LIGHT", LV_SYMBOL_POWER, false},
        {"FAN",   LV_SYMBOL_SETTINGS, false},
        {"FACE ID", LV_SYMBOL_WARNING, false},  // special handler
        {"ALARM", LV_SYMBOL_WARNING, true},
    };

    int btn_gap = 12;
    int btn_w = (w - btn_gap) / 2;
    int btn_h = (ctrl_h - btn_gap) / 2;

    for (int i = 0; i < 4; i++) {
        int bx = (i % 2) * (btn_w + btn_gap);
        int by = (i / 2) * (btn_h + btn_gap);

        lv_obj_t *btn = lv_button_create(ctrl_panel);
        lv_obj_set_pos(btn, bx, by);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_set_style_bg_color(btn, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_50, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(btn, btns[i].is_alarm ? lv_color_hex(0x660011) : UI_BORDER, LV_PART_MAIN);
        lv_obj_set_style_radius(btn, 8, LV_PART_MAIN);

        // Icon (use LVGL symbol)
        lv_obj_t *icon = lv_label_create(btn);
        lv_label_set_text(icon, btns[i].icon);
        lv_obj_set_style_text_color(icon,
            btns[i].is_alarm ? UI_RED : UI_TEXT_DARK, LV_PART_MAIN);
        lv_obj_set_style_text_font(icon, UI_FONT_MED, LV_PART_MAIN);
        lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 8);

        // Label
        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, btns[i].label);
        lv_obj_set_style_text_color(lbl,
            btns[i].is_alarm ? UI_RED : UI_TEXT_MAIN, LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -8);

        // FACE ID has special handler
        if (i == 2) {
            lv_obj_add_event_cb(btn, faceIdClicked, LV_EVENT_CLICKED, this);
        }
    }
}

void UIDashboard::activate()
{
    m_chart_timer = lv_timer_create(chartTimerCb, 80, this);
    m_env_timer = lv_timer_create(envTimerCb, 50, this);
}

void UIDashboard::deactivate()
{
    if (m_chart_timer) { lv_timer_del(m_chart_timer); m_chart_timer = nullptr; }
    if (m_env_timer) { lv_timer_del(m_env_timer); m_env_timer = nullptr; }
}

void UIDashboard::selectFloor(int floor)
{
    if (m_is_moving || floor == m_current_floor) return;

    int from = m_current_floor;

    // Clear previous active
    if (from < 1 || from > 4) from = 1;
    int prev_idx = 3 - (from - 1);

    lv_obj_set_style_bg_color(m_floor_btns[prev_idx], lv_color_white(), LV_PART_MAIN); // dummy
    lv_obj_set_style_bg_opa(m_floor_btns[prev_idx], LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_floor_btns[prev_idx], UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(m_floor_btns[prev_idx], 0, LV_PART_MAIN);
    lv_obj_t *pl = lv_obj_get_child(m_floor_btns[prev_idx], 0);
    lv_obj_set_style_text_color(pl, UI_TEXT_MAIN, LV_PART_MAIN);

    // Set new active
    int new_idx = 3 - (floor - 1);
    lv_obj_set_style_bg_color(m_floor_btns[new_idx], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_floor_btns[new_idx], LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_floor_btns[new_idx], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(m_floor_btns[new_idx], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(m_floor_btns[new_idx], 30, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(m_floor_btns[new_idx], LV_OPA_60, LV_PART_MAIN);
    lv_obj_t *nl = lv_obj_get_child(m_floor_btns[new_idx], 0);
    lv_obj_set_style_text_color(nl, lv_color_black(), LV_PART_MAIN);

    m_current_floor = floor;
    m_is_moving = true;

    const char *dir = (floor > from) ? "UP" : "DOWN";
    char buf[16];
    snprintf(buf, sizeof(buf), "MOVING %s", dir);
    updateStatusText(buf, UI_PURPLE);

    // Show direction indicator
    lv_obj_clear_flag(m_dir_container, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(m_dir_arrow, (floor > from) ? LV_SYMBOL_UP : LV_SYMBOL_DOWN);

    startCabinAnimation();
}

void UIDashboard::updateStatusText(const char *text, lv_color_t color)
{
    lv_label_set_text(m_status_label, text);
    lv_obj_set_style_text_color(m_status_label, color, LV_PART_MAIN);
}

void UIDashboard::startCabinAnimation()
{
    int target_y = FLOOR_Y[m_current_floor - 1];

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, m_cabin);
    lv_anim_set_exec_cb(&a, anim_y_cb_wrapper);
    lv_anim_set_values(&a, lv_obj_get_y(m_cabin), target_y);
    lv_anim_set_duration(&a, 2000);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_completed_cb(&a, [](lv_anim_t *a) {
        auto *self = (UIDashboard *)lv_anim_get_user_data(a);
        self->m_is_moving = false;
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", self->m_current_floor);
        lv_label_set_text(self->m_cabin_floor_text, buf);
        self->updateStatusText("STANDBY", UI_CYAN);
        lv_obj_add_flag(self->m_dir_container, LV_OBJ_FLAG_HIDDEN);
    });
    lv_anim_set_user_data(&a, this);
    lv_anim_start(&a);

    // Update cabin floor text
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", m_current_floor);
    // text updated in completed callback
}

void UIDashboard::setBarValue(lv_obj_t *bar, lv_obj_t *label, int value, int max, const char *unit)
{
    lv_bar_set_range(bar, 0, max);
    lv_bar_set_value(bar, (value * 100) / max, LV_ANIM_ON);
    char buf[32];
    snprintf(buf, sizeof(buf), "%d%s", value, unit);
    lv_label_set_text(label, buf);
}

void UIDashboard::floorBtnHandler(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    lv_obj_t *btn = lv_event_get_target_obj(e);
    for (int i = 0; i < 4; i++) {
        if (self->m_floor_btns[i] == btn) {
            self->selectFloor(4 - i); // btn[0]=F4→floor4, btn[3]=F1→floor1
            return;
        }
    }
}

void UIDashboard::faceIdClicked(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    if (self->m_on_face_id_click) {
        self->m_on_face_id_click();
    }
}

void UIDashboard::chartTimerCb(lv_timer_t *t)
{
    auto *self = (UIDashboard *)lv_timer_get_user_data(t);
    if (!self->m_chart_series) return;

    static int32_t last_val = 50;
    int32_t fluctuation = (rand() % 30) - 15;
    int32_t new_val = last_val + fluctuation;
    if (new_val < 0) new_val = 0;
    if (new_val > 100) new_val = 100;
    last_val = new_val;

    lv_chart_set_next_value((lv_obj_t*)self->m_chart, self->m_chart_series, new_val);
}

void UIDashboard::envTimerCb(lv_timer_t *t)
{
    auto *self = (UIDashboard *)lv_timer_get_user_data(t);
    static int step = 0;
    step++;
    if (step > 30) {
        lv_timer_del(t);
        self->m_env_timer = nullptr;
        return;
    }
    // Animate values up to target over ~1.5 seconds
    int v = (step < 30) ? (step * 24 / 30) : 24;
    self->setBarValue(self->m_temp_bar, self->m_temp_val, v, 60, " C");
    int h = (step < 30) ? (step * 45 / 30) : 45;
    self->setBarValue(self->m_hum_bar, self->m_hum_val, h, 100, "%");
    int g = (step < 30) ? (step * 120 / 30) : 120;
    self->setBarValue(self->m_gas_bar, self->m_gas_val, g, 300, " ppm");
}

} // namespace ui
