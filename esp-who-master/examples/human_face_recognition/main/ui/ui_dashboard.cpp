#include "ui_dashboard.hpp"
#include "ui_colors.hpp"
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include <cstdio>
#include <cstdlib>

static const char *TAG = "UIDashboard";

namespace ui {

// Cabin y for each floor (relative to shaft inner area). F1=bottom, F4=top.
static const int FLOOR_Y[4] = { 250, 170, 90, 10 };
static const int FLOOR_DEFAULT = 0; // F1

static void anim_y_cb_wrapper(void *obj, int32_t v) {
    lv_obj_set_y((lv_obj_t*)obj, v);
}

static void anim_opa_cb(void *obj, int32_t v) {
    lv_obj_set_style_opa((lv_obj_t *)obj, v, LV_PART_MAIN);
}

UIDashboard::UIDashboard(std::function<void()> on_face_id_click)
    : m_screen(nullptr),
      m_left_panel(nullptr), m_shaft_panel(nullptr),
      m_env_panel(nullptr), m_ctrl_panel(nullptr),
      m_chart_timer(nullptr),
      m_current_floor(FLOOR_DEFAULT), m_is_moving(false),
      m_fan_on(false), m_danger_level(0),
      m_password_dialog(nullptr), m_password_textarea(nullptr),
      m_password_btnm(nullptr), m_password_len(0),
      m_on_face_id_click(on_face_id_click),
      m_recovering_overlay(nullptr)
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

    // Register UART callbacks (called from uart_rx task on CPU1)
    // LVGL is NOT thread-safe — every callback MUST take the display mutex
    auto &uart = UARTLink::instance();
    uart.setTempCallback([this](int v) {
        bsp_display_lock(0); setEnvTemp(v); bsp_display_unlock();
    });
    uart.setHumCallback([this](int v) {
        bsp_display_lock(0); setEnvHum(v); bsp_display_unlock();
    });
    uart.setGasCallback([this](int v) {
        bsp_display_lock(0); setEnvGas(v); bsp_display_unlock();
    });
    uart.setDangerCallback([this](int v) {
        bsp_display_lock(0); setDangerLevel(v); bsp_display_unlock();
    });
    uart.setFloorCallback([this](int v) {
        if (v >= 1 && v <= 4 && v != m_current_floor + 1) {
            bsp_display_lock(0);
            selectFloor(v, false);  // don't echo CMD back to S3
            bsp_display_unlock();
        }
    });
    uart.setDangerHighCallback([this]() {
        bsp_display_lock(0);
        setDangerLevel(2);
        bsp_display_unlock();
        UARTLink::instance().sendCmdAlarm();
        if (m_on_danger_high) m_on_danger_high();  // triggers auto-ring call
    });
    ESP_LOGI(TAG, "Dashboard created, UART callbacks registered");
}

void UIDashboard::createLeftPanel(int x, int y, int w, int h)
{
    m_left_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(m_left_panel, x, y);
    lv_obj_set_size(m_left_panel, w, h);
    lv_obj_set_style_bg_color(m_left_panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_left_panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_left_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_left_panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(m_left_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_left_panel, 15, LV_PART_MAIN);
    lv_obj_clear_flag(m_left_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title1 = lv_label_create(m_left_panel);
    lv_label_set_text(title1, "SYS STATUS");
    lv_obj_set_style_text_color(title1, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(title1, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(title1, LV_ALIGN_TOP_LEFT, 0, 0);

    m_status_label = lv_label_create(m_left_panel);
    lv_label_set_text(m_status_label, "STANDBY");
    lv_obj_set_style_text_color(m_status_label, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_status_label, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_align(m_status_label, LV_ALIGN_TOP_LEFT, 0, 30);

    lv_obj_t *title2 = lv_label_create(m_left_panel);
    lv_label_set_text(title2, "FLOOR SELECT");
    lv_obj_set_style_text_color(title2, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(title2, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(title2, LV_ALIGN_TOP_LEFT, 0, 110);

    const char *floor_names[] = { "F4", "F3", "F2", "F1" };
    int btn_h = (h - 140 - 4 * 10) / 4;

    for (int i = 0; i < 4; i++) {
        m_floor_btns[i] = lv_button_create(m_left_panel);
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

    // F1 active by default (index 3)
    lv_obj_set_style_bg_color(m_floor_btns[3], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_floor_btns[3], LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_floor_btns[3], UI_CYAN, LV_PART_MAIN);
    lv_obj_t *f1l = lv_obj_get_child(m_floor_btns[3], 0);
    lv_obj_set_style_text_color(f1l, lv_color_black(), LV_PART_MAIN);
}

void UIDashboard::createCenterPanel(int x, int y, int w, int h)
{
    int shaft_h = 360;
    int gap = 15;
    int chart_h = h - shaft_h - gap;

    // === Shaft Container ===
    m_shaft_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(m_shaft_panel, x, y);
    lv_obj_set_size(m_shaft_panel, w, shaft_h);
    lv_obj_set_style_bg_color(m_shaft_panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_shaft_panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_shaft_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_shaft_panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(m_shaft_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_shaft_panel, 0, LV_PART_MAIN);
    lv_obj_clear_flag(m_shaft_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *shaft_title = lv_label_create(m_shaft_panel);
    lv_label_set_text(shaft_title, "MAIN SHAFT HUD");
    lv_obj_set_style_text_color(shaft_title, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(shaft_title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(shaft_title, 15, 15);

    int shaft_area_w = 140;
    int shaft_area_x = (w - shaft_area_w) / 2;
    int shaft_area_y = 30;
    int shaft_area_h = shaft_h - 40;

    // Left dashed line
    lv_obj_t *line_l = lv_line_create(m_shaft_panel);
    lv_obj_clear_flag(line_l, LV_OBJ_FLAG_SCROLLABLE);
    lv_point_precise_t pts_l[] = {{(lv_value_precise_t)shaft_area_x, (lv_value_precise_t)shaft_area_y},
                                   {(lv_value_precise_t)shaft_area_x, (lv_value_precise_t)(shaft_area_y + shaft_area_h)}};
    lv_line_set_points(line_l, pts_l, 2);
    lv_obj_set_style_line_color(line_l, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_line_width(line_l, 2, LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(line_l, 6, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(line_l, 6, LV_PART_MAIN);

    // Right dashed line
    lv_obj_t *line_r = lv_line_create(m_shaft_panel);
    lv_obj_clear_flag(line_r, LV_OBJ_FLAG_SCROLLABLE);
    lv_point_precise_t pts_r[] = {{(lv_value_precise_t)(shaft_area_x + shaft_area_w), (lv_value_precise_t)shaft_area_y},
                                   {(lv_value_precise_t)(shaft_area_x + shaft_area_w), (lv_value_precise_t)(shaft_area_y + shaft_area_h)}};
    lv_line_set_points(line_r, pts_r, 2);
    lv_obj_set_style_line_color(line_r, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_line_width(line_r, 2, LV_PART_MAIN);
    lv_obj_set_style_line_dash_width(line_r, 6, LV_PART_MAIN);
    lv_obj_set_style_line_dash_gap(line_r, 6, LV_PART_MAIN);

    // Floor markers aligned with cabin positions
    const char *marks[] = {"F1", "F2", "F3", "F4"};
    for (int i = 0; i < 4; i++) {
        int marker_y = FLOOR_Y[i] + 30; // cabin center

        lv_obj_t *dash = lv_line_create(m_shaft_panel);
        lv_obj_clear_flag(dash, LV_OBJ_FLAG_SCROLLABLE);
        lv_point_precise_t dp[] = {{(lv_value_precise_t)(shaft_area_x - 30), (lv_value_precise_t)marker_y},
                                     {(lv_value_precise_t)shaft_area_x, (lv_value_precise_t)marker_y}};
        lv_line_set_points(dash, dp, 2);
        lv_obj_set_style_line_color(dash, UI_BORDER, LV_PART_MAIN);
        lv_obj_set_style_line_width(dash, 1, LV_PART_MAIN);

        lv_obj_t *mark = lv_label_create(m_shaft_panel);
        lv_label_set_text(mark, marks[3-i]);
        lv_obj_set_style_text_color(mark, UI_TEXT_DARK, LV_PART_MAIN);
        lv_obj_set_style_text_font(mark, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(mark, LV_ALIGN_RIGHT_MID, shaft_area_x - 35, marker_y - shaft_area_y);
    }

    // Cabin
    int cabin_w = 90;
    int cabin_h = 60;
    int cabin_x = shaft_area_x + (shaft_area_w - cabin_w) / 2;

    m_cabin = lv_obj_create(m_shaft_panel);
    lv_obj_set_size(m_cabin, cabin_w, cabin_h);
    lv_obj_set_pos(m_cabin, cabin_x, FLOOR_Y[0]);
    lv_obj_set_style_bg_color(m_cabin, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_cabin, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_cabin, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_cabin, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_radius(m_cabin, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_cabin, 0, LV_PART_MAIN);

    m_cabin_floor_text = lv_label_create(m_cabin);
    lv_label_set_text(m_cabin_floor_text, "1");
    lv_obj_set_style_text_color(m_cabin_floor_text, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(m_cabin_floor_text, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_center(m_cabin_floor_text);

    // Direction indicator
    m_dir_container = lv_obj_create(m_shaft_panel);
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

    m_chart = (lv_chart_t*)lv_chart_create(chart_panel);
    lv_obj_set_size((lv_obj_t*)m_chart, w - 50, chart_h - 40);
    lv_obj_align((lv_obj_t*)m_chart, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa((lv_obj_t*)m_chart, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width((lv_obj_t*)m_chart, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all((lv_obj_t*)m_chart, 0, LV_PART_MAIN);

    lv_chart_set_type((lv_obj_t*)m_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count((lv_obj_t*)m_chart, 50);
    lv_chart_set_update_mode((lv_obj_t*)m_chart, LV_CHART_UPDATE_MODE_SHIFT);
    lv_chart_set_range((lv_obj_t*)m_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    m_chart_series = lv_chart_add_series((lv_obj_t*)m_chart, UI_CYAN, LV_CHART_AXIS_PRIMARY_Y);
    lv_chart_set_div_line_count((lv_obj_t*)m_chart, 0, 0);
}

void UIDashboard::createRightPanel(int x, int y, int w, int h)
{
    int env_h = 260;
    int ctrl_h = h - env_h - 15;

    // === Environment Panel ===
    m_env_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(m_env_panel, x, y);
    lv_obj_set_size(m_env_panel, w, env_h);
    lv_obj_set_style_bg_color(m_env_panel, UI_CYAN_GLOW, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_env_panel, LV_OPA_10, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_env_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_env_panel, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_radius(m_env_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_env_panel, 15, LV_PART_MAIN);
    lv_obj_clear_flag(m_env_panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *env_title = lv_label_create(m_env_panel);
    lv_label_set_text(env_title, "ENVIRONMENT");
    lv_obj_set_style_text_color(env_title, UI_TEXT_DARK, LV_PART_MAIN);
    lv_obj_set_style_text_font(env_title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(env_title, LV_ALIGN_TOP_LEFT, 0, 0);

    auto create_env_item = [&](const char *name, int item_y,
                                lv_obj_t **bar_out, lv_obj_t **val_out, lv_color_t bar_color) {
        lv_obj_t *hdr = lv_label_create(m_env_panel);
        lv_label_set_text(hdr, name);
        lv_obj_set_style_text_color(hdr, UI_TEXT_MAIN, LV_PART_MAIN);
        lv_obj_set_style_text_font(hdr, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(hdr, LV_ALIGN_TOP_LEFT, 0, item_y);

        *val_out = lv_label_create(m_env_panel);
        lv_label_set_text(*val_out, "--");
        lv_obj_set_style_text_color(*val_out, bar_color, LV_PART_MAIN);
        lv_obj_set_style_text_font(*val_out, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(*val_out, LV_ALIGN_TOP_RIGHT, 0, item_y);

        *bar_out = lv_bar_create(m_env_panel);
        lv_obj_set_size(*bar_out, w - 30, 10);
        lv_obj_align(*bar_out, LV_ALIGN_TOP_LEFT, 0, item_y + 25);
        lv_obj_set_style_bg_color(*bar_out, bar_color, LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(*bar_out, LV_OPA_10, LV_PART_MAIN);
        lv_obj_set_style_radius(*bar_out, 5, LV_PART_MAIN);
        lv_bar_set_range(*bar_out, 0, 100);
        lv_bar_set_value(*bar_out, 0, LV_ANIM_OFF);
    };

    create_env_item("TEMP (CABIN)",  35, &m_temp_bar, &m_temp_val, UI_CYAN);
    create_env_item("HUMIDITY",     100, &m_hum_bar,  &m_hum_val,  UI_CYAN);
    create_env_item("AIR QUALITY",  165, &m_gas_bar,  &m_gas_val,  lv_color_hex(0xffcc00));

    // === Control Panel (2x2 grid) ===
    m_ctrl_panel = lv_obj_create(m_screen);
    lv_obj_set_pos(m_ctrl_panel, x, y + env_h + 15);
    lv_obj_set_size(m_ctrl_panel, w, ctrl_h);
    lv_obj_set_style_bg_opa(m_ctrl_panel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_ctrl_panel, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_ctrl_panel, 0, LV_PART_MAIN);

    int btn_gap = 12;
    int btn_w = (w - btn_gap) / 2;
    int btn_h = (ctrl_h - btn_gap) / 2;

    // Helper to create a ctrl button
    auto make_btn = [&](int idx, const char *label_text, bool is_alarm,
                        lv_obj_t **btn_out, lv_obj_t **icon_out, lv_obj_t **lbl_out,
                        lv_event_cb_t handler) {
        int bx = (idx % 2) * (btn_w + btn_gap);
        int by = (idx / 2) * (btn_h + btn_gap);

        lv_obj_t *btn = lv_button_create(m_ctrl_panel);
        lv_obj_set_pos(btn, bx, by);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_set_style_bg_color(btn, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_50, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(btn, is_alarm ? lv_color_hex(0x660011) : UI_BORDER, LV_PART_MAIN);
        lv_obj_set_style_radius(btn, 8, LV_PART_MAIN);

        if (icon_out) {
            *icon_out = lv_label_create(btn);
            lv_label_set_text(*icon_out, LV_SYMBOL_POWER);
            lv_obj_set_style_text_color(*icon_out, is_alarm ? UI_RED : UI_TEXT_DARK, LV_PART_MAIN);
            lv_obj_set_style_text_font(*icon_out, UI_FONT_MED, LV_PART_MAIN);
            lv_obj_align(*icon_out, LV_ALIGN_TOP_MID, 0, 8);
        }

        if (lbl_out) {
            *lbl_out = lv_label_create(btn);
            lv_label_set_text(*lbl_out, label_text);
            lv_obj_set_style_text_color(*lbl_out, is_alarm ? UI_RED : UI_TEXT_MAIN, LV_PART_MAIN);
            lv_obj_set_style_text_font(*lbl_out, &lv_font_montserrat_14, LV_PART_MAIN);
            lv_obj_align(*lbl_out, LV_ALIGN_BOTTOM_MID, 0, -8);
        }

        lv_obj_add_event_cb(btn, handler, LV_EVENT_CLICKED, this);
        *btn_out = btn;
    };

    // 0: PASSWORD, 1: FAN
    make_btn(0, "PASSWORD", false, &m_btn_password, &m_btn_password_icon, &m_btn_password_label, passwordClicked);
    make_btn(1, "FAN",      false, &m_btn_fan,      &m_btn_fan_icon,      &m_btn_fan_label,      fanClicked);

    // Override the icon for password button (make_btn sets LV_SYMBOL_POWER by default)
    lv_label_set_text(m_btn_password_icon, LV_SYMBOL_KEYBOARD);

    // ALARM button (position idx=3, bottom-right)
    {
        int bx = btn_w + btn_gap, by = btn_h + btn_gap;
        m_btn_alarm = lv_button_create(m_ctrl_panel);
        lv_obj_set_pos(m_btn_alarm, bx, by);
        lv_obj_set_size(m_btn_alarm, btn_w, btn_h);
        lv_obj_set_style_bg_color(m_btn_alarm, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(m_btn_alarm, LV_OPA_50, LV_PART_MAIN);
        lv_obj_set_style_border_width(m_btn_alarm, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(m_btn_alarm, lv_color_hex(0x660011), LV_PART_MAIN);
        lv_obj_set_style_radius(m_btn_alarm, 8, LV_PART_MAIN);

        lv_obj_t *icon = lv_label_create(m_btn_alarm);
        lv_label_set_text(icon, LV_SYMBOL_WARNING);
        lv_obj_set_style_text_color(icon, UI_RED, LV_PART_MAIN);
        lv_obj_set_style_text_font(icon, UI_FONT_MED, LV_PART_MAIN);
        lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 8);

        lv_obj_t *lbl = lv_label_create(m_btn_alarm);
        lv_label_set_text(lbl, "ALARM");
        lv_obj_set_style_text_color(lbl, UI_RED, LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -8);

        lv_obj_add_event_cb(m_btn_alarm, alarmClicked, LV_EVENT_CLICKED, this);
    }

    // FACE ID button (special — triggers screen switch)
    {
        int bx = 0;
        int by = btn_h + btn_gap;
        lv_obj_t *btn = lv_button_create(m_ctrl_panel);
        lv_obj_set_pos(btn, bx, by);
        lv_obj_set_size(btn, btn_w, btn_h);
        lv_obj_set_style_bg_color(btn, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, LV_OPA_50, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(btn, UI_BORDER, LV_PART_MAIN);
        lv_obj_set_style_radius(btn, 8, LV_PART_MAIN);

        lv_obj_t *icon = lv_label_create(btn);
        lv_label_set_text(icon, LV_SYMBOL_EYE_OPEN);
        lv_obj_set_style_text_color(icon, UI_TEXT_DARK, LV_PART_MAIN);
        lv_obj_set_style_text_font(icon, UI_FONT_MED, LV_PART_MAIN);
        lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 8);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, "FACE ID");
        lv_obj_set_style_text_color(lbl, UI_TEXT_MAIN, LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_align(lbl, LV_ALIGN_BOTTOM_MID, 0, -8);

        lv_obj_add_event_cb(btn, faceIdClicked, LV_EVENT_CLICKED, this);
    }
}

void UIDashboard::activate()
{
    m_chart_timer = lv_timer_create(chartTimerCb, 80, this);
}

void UIDashboard::deactivate()
{
    if (m_chart_timer) { lv_timer_del(m_chart_timer); m_chart_timer = nullptr; }
}

// ============ Floor Selection ============

void UIDashboard::selectFloor(int floor, bool notify_s3)
{
    if (m_is_moving || floor == m_current_floor + 1) return;

    int prev_idx = 3 - m_current_floor;
    lv_obj_set_style_bg_opa(m_floor_btns[prev_idx], LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_floor_btns[prev_idx], UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(m_floor_btns[prev_idx], 0, LV_PART_MAIN);
    lv_obj_t *pl = lv_obj_get_child(m_floor_btns[prev_idx], 0);
    lv_obj_set_style_text_color(pl, UI_TEXT_MAIN, LV_PART_MAIN);

    int new_idx = 3 - (floor - 1);
    lv_obj_set_style_bg_color(m_floor_btns[new_idx], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_floor_btns[new_idx], LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_floor_btns[new_idx], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(m_floor_btns[new_idx], UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(m_floor_btns[new_idx], 30, LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(m_floor_btns[new_idx], LV_OPA_60, LV_PART_MAIN);
    lv_obj_t *nl = lv_obj_get_child(m_floor_btns[new_idx], 0);
    lv_obj_set_style_text_color(nl, lv_color_black(), LV_PART_MAIN);

    int old_floor = m_current_floor;
    m_current_floor = floor - 1;
    m_is_moving = true;

    const char *dir = (floor > old_floor + 1) ? "UP" : "DOWN";
    char buf[16];
    snprintf(buf, sizeof(buf), "MOVING %s", dir);
    updateStatusText(buf, UI_PURPLE);

    lv_obj_clear_flag(m_dir_container, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(m_dir_arrow, (floor > old_floor + 1) ? LV_SYMBOL_UP : LV_SYMBOL_DOWN);

    startCabinAnimation();

    if (notify_s3) {
        UARTLink::instance().sendCmdFloor(floor);
    }
}

void UIDashboard::updateStatusText(const char *text, lv_color_t color)
{
    lv_label_set_text(m_status_label, text);
    lv_obj_set_style_text_color(m_status_label, color, LV_PART_MAIN);
}

void UIDashboard::startCabinAnimation()
{
    int target_y = FLOOR_Y[m_current_floor];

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
        snprintf(buf, sizeof(buf), "%d", self->m_current_floor + 1);
        lv_label_set_text(self->m_cabin_floor_text, buf);
        if (self->m_danger_level == 0) {
            self->updateStatusText("STANDBY", UI_CYAN);
        } else if (self->m_danger_level == 1) {
            self->updateStatusText("WARNING", lv_color_hex(0xff8800));
        } else if (self->m_danger_level == 2) {
            self->updateStatusText("LOCKED!!", UI_RED);
        }
        lv_obj_add_flag(self->m_dir_container, LV_OBJ_FLAG_HIDDEN);
    });
    lv_anim_set_user_data(&a, this);
    lv_anim_start(&a);
}

void UIDashboard::setBarValue(lv_obj_t *bar, lv_obj_t *label, int value, int max, const char *unit)
{
    lv_bar_set_range(bar, 0, max);
    int pct = (value * 100) / max;
    if (pct > 100) pct = 100;
    if (pct < 0) pct = 0;
    lv_bar_set_value(bar, pct, LV_ANIM_ON);
    char buf[32];
    snprintf(buf, sizeof(buf), "%d%s", value, unit);
    lv_label_set_text(label, buf);
}

// ============ UART Data Updates ============

void UIDashboard::setEnvTemp(int value) { setBarValue(m_temp_bar, m_temp_val, value, 60, " C"); }
void UIDashboard::setEnvHum(int value)  { setBarValue(m_hum_bar, m_hum_val, value, 100, "%"); }
void UIDashboard::setEnvGas(int value)  { setBarValue(m_gas_bar, m_gas_val, value, 300, " ppm"); }

void UIDashboard::setDangerLevel(int level)
{
    if (level < 0) level = 0;
    if (level > 2) level = 2;
    m_danger_level = level;
    applyDangerTheme();

    if (level == 2 && m_on_danger) {
        m_on_danger();
    }
}

void UIDashboard::applyDangerTheme()
{
    lv_color_t danger_color, border_color;
    const char *status_text;
    bool blink = false;

    switch (m_danger_level) {
        case 0: // NORMAL
            danger_color = UI_CYAN;
            border_color = UI_BORDER;
            status_text = "STANDBY";
            break;
        case 1: // WARNING
            danger_color = lv_color_hex(0xff8800);
            border_color = lv_color_hex(0xff8800);
            status_text = "WARNING";
            break;
        case 2: // DANGER
            danger_color = UI_RED;
            border_color = UI_RED;
            status_text = "LOCKED!!";
            blink = true;
            break;
        default: return;
    }

    bsp_display_lock(0);

    // 1) Screen border — red glow on DANGER, hidden otherwise
    if (m_danger_level == 2) {
        lv_obj_set_style_border_width(m_screen, 2, LV_PART_MAIN);
        lv_obj_set_style_border_color(m_screen, UI_RED, LV_PART_MAIN);
    } else {
        lv_obj_set_style_border_width(m_screen, 0, LV_PART_MAIN);
    }

    // 2) Three panel borders
    lv_obj_set_style_border_color(m_left_panel, border_color, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_shaft_panel, border_color, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_env_panel, border_color, LV_PART_MAIN);

    // 3) Status text
    updateStatusText(status_text, danger_color);

    // 4) Cabin border + red glow only on DANGER
    lv_obj_set_style_border_color(m_cabin, danger_color, LV_PART_MAIN);
    if (m_danger_level == 2) {
        lv_obj_set_style_shadow_color(m_cabin, UI_RED, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(m_cabin, 30, LV_PART_MAIN);
        lv_obj_set_style_shadow_opa(m_cabin, LV_OPA_60, LV_PART_MAIN);
    } else {
        lv_obj_set_style_shadow_width(m_cabin, 0, LV_PART_MAIN);
    }

    // 5) Chart waveform color — red on DANGER
    if (m_chart_series) {
        lv_chart_set_series_color((lv_obj_t*)m_chart, m_chart_series,
            (m_danger_level == 2) ? UI_RED : UI_CYAN);
    }

    // 6) Status blink animation on DANGER
    if (blink) {
        lv_anim_init(&m_blink_anim);
        lv_anim_set_var(&m_blink_anim, m_status_label);
        lv_anim_set_exec_cb(&m_blink_anim, anim_opa_cb);
        lv_anim_set_values(&m_blink_anim, LV_OPA_COVER, LV_OPA_0);
        lv_anim_set_duration(&m_blink_anim, 500);
        lv_anim_set_repeat_count(&m_blink_anim, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_playback_duration(&m_blink_anim, 500);
        lv_anim_start(&m_blink_anim);
    } else {
        lv_anim_delete(m_status_label, anim_opa_cb);
        lv_obj_set_style_opa(m_status_label, LV_OPA_COVER, LV_PART_MAIN);
    }

    bsp_display_unlock();
}

// ============ Button Toggle: FAN ============

void UIDashboard::toggleFan()
{
    m_fan_on = !m_fan_on;
    UARTLink::instance().sendCmdFan(m_fan_on);

    lv_color_t col = m_fan_on ? UI_CYAN : UI_TEXT_DARK;
    lv_obj_set_style_text_color(m_btn_fan_icon, col, LV_PART_MAIN);
    lv_obj_set_style_text_color(m_btn_fan_label, m_fan_on ? UI_CYAN : UI_TEXT_MAIN, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_btn_fan, m_fan_on ? LV_OPA_30 : LV_OPA_50, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_btn_fan, m_fan_on ? UI_CYAN : UI_BORDER, LV_PART_MAIN);
}

// ============ Event Handlers ============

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

void UIDashboard::fanClicked(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    self->toggleFan();
}

void UIDashboard::alarmClicked(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    self->setDangerLevel(2);
    UARTLink::instance().sendCmdAlarm();
}

void UIDashboard::faceIdClicked(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    if (self->m_on_face_id_click) self->m_on_face_id_click();
}

void UIDashboard::chartTimerCb(lv_timer_t *t)
{
    auto *self = (UIDashboard *)lv_timer_get_user_data(t);
    static int32_t last_val = 50;
    int32_t fluctuation = (rand() % 30) - 15;
    int32_t new_val = last_val + fluctuation;
    if (new_val < 0) new_val = 0;
    if (new_val > 100) new_val = 100;
    last_val = new_val;
    lv_chart_set_next_value((lv_obj_t*)self->m_chart, self->m_chart_series, new_val);
}

void UIDashboard::showRecovering()
{
    bsp_display_lock(0);
    m_recovering_overlay = lv_obj_create(m_screen);
    lv_obj_set_size(m_recovering_overlay, 1024, 600);
    lv_obj_set_pos(m_recovering_overlay, 0, 0);
    lv_obj_set_style_bg_color(m_recovering_overlay, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_recovering_overlay, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_recovering_overlay, 0, LV_PART_MAIN);

    lv_obj_t *label = lv_label_create(m_recovering_overlay);
    lv_label_set_text(label, "System recovering...");
    lv_obj_set_style_text_color(label, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_center(label);
    bsp_display_unlock();
}

void UIDashboard::hideRecovering()
{
    if (m_recovering_overlay) {
        bsp_display_lock(0);
        lv_obj_del(m_recovering_overlay);
        m_recovering_overlay = nullptr;
        bsp_display_unlock();
    }
}

// ============ Password Dialog ============

void UIDashboard::showPasswordDialog()
{
    // Full-screen scrim (click to cancel)
    m_password_dialog = lv_obj_create(lv_screen_active());
    lv_obj_set_size(m_password_dialog, 1024, 600);
    lv_obj_set_pos(m_password_dialog, 0, 0);
    lv_obj_set_style_bg_color(m_password_dialog, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_password_dialog, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_password_dialog, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(m_password_dialog, passwordCancelHandler, LV_EVENT_CLICKED, this);

    // Card
    lv_obj_t *card = lv_obj_create(m_password_dialog);
    lv_obj_set_size(card, 420, 480);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0a1628), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 20, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    // Title
    lv_obj_t *title = lv_label_create(card);
    lv_label_set_text(title, "ENTER PASSWORD");
    lv_obj_set_style_text_color(title, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(title, UI_FONT_MED, LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    // Close button (X)
    lv_obj_t *close_btn = lv_button_create(card);
    lv_obj_set_size(close_btn, 36, 36);
    lv_obj_align(close_btn, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0x330011), LV_PART_MAIN);
    lv_obj_set_style_radius(close_btn, 6, LV_PART_MAIN);
    lv_obj_add_event_cb(close_btn, passwordCancelHandler, LV_EVENT_CLICKED, this);
    lv_obj_t *close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(close_lbl, UI_RED, LV_PART_MAIN);
    lv_obj_center(close_lbl);

    // Password display (textarea in password mode, non-editable via keypad only)
    m_password_textarea = lv_textarea_create(card);
    lv_obj_set_size(m_password_textarea, 376, 52);
    lv_obj_align(m_password_textarea, LV_ALIGN_TOP_MID, 0, 50);
    lv_textarea_set_password_mode(m_password_textarea, true);
    lv_textarea_set_one_line(m_password_textarea, true);
    lv_textarea_set_max_length(m_password_textarea, 16);
    lv_obj_set_style_bg_color(m_password_textarea, lv_color_hex(0x030811), LV_PART_MAIN);
    lv_obj_set_style_border_color(m_password_textarea, UI_BORDER, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_password_textarea, 1, LV_PART_MAIN);
    lv_obj_set_style_text_color(m_password_textarea, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(m_password_textarea, UI_FONT_LARGE, LV_PART_MAIN);
    lv_obj_set_style_radius(m_password_textarea, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_left(m_password_textarea, 16, LV_PART_MAIN);
    lv_textarea_set_text(m_password_textarea, "");
    lv_obj_remove_flag(m_password_textarea, LV_OBJ_FLAG_CLICKABLE);
    m_password_len = 0;
    m_password_buf[0] = '\0';

    // Button matrix keypad: 4 rows x 3 cols
    static const char *keypad_map[] = {
        "1", "2", "3", "\n",
        "4", "5", "6", "\n",
        "7", "8", "9", "\n",
        LV_SYMBOL_BACKSPACE, "0", LV_SYMBOL_OK, "\n",
        ""
    };

    m_password_btnm = lv_buttonmatrix_create(card);
    lv_buttonmatrix_set_map(m_password_btnm, keypad_map);
    lv_obj_set_size(m_password_btnm, 376, 280);
    lv_obj_align(m_password_btnm, LV_ALIGN_BOTTOM_MID, 0, 0);

    // Button matrix overall style
    lv_obj_set_style_pad_all(m_password_btnm, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_password_btnm, LV_OPA_TRANSP, LV_PART_MAIN);

    // Individual button styling
    lv_obj_set_style_bg_color(m_password_btnm, lv_color_hex(0x003344), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(m_password_btnm, LV_OPA_50, LV_PART_ITEMS);
    lv_obj_set_style_text_color(m_password_btnm, UI_CYAN, LV_PART_ITEMS);
    lv_obj_set_style_text_font(m_password_btnm, UI_FONT_MED, LV_PART_ITEMS);
    lv_obj_set_style_radius(m_password_btnm, 6, LV_PART_ITEMS);
    lv_obj_set_style_border_width(m_password_btnm, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(m_password_btnm, UI_BORDER, LV_PART_ITEMS);

    lv_obj_add_event_cb(m_password_btnm, passwordDigitHandler, LV_EVENT_VALUE_CHANGED, this);

    ESP_LOGI(TAG, "Password dialog opened");
}

void UIDashboard::closePasswordDialog()
{
    if (m_password_dialog) {
        lv_obj_del(m_password_dialog);
        m_password_dialog = nullptr;
        m_password_textarea = nullptr;
        m_password_btnm = nullptr;
        m_password_len = 0;
        m_password_buf[0] = '\0';
        ESP_LOGI(TAG, "Password dialog closed");
    }
}

void UIDashboard::passwordClicked(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    if (self->m_password_dialog) return; // already open
    self->showPasswordDialog();
}

void UIDashboard::passwordDigitHandler(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    lv_obj_t *btnm = lv_event_get_target_obj(e);
    uint32_t btn_id = lv_buttonmatrix_get_selected_button(btnm);
    const char *txt = lv_buttonmatrix_get_button_text(btnm, btn_id);

    if (!txt) return;

    if (strcmp(txt, LV_SYMBOL_OK) == 0) {
        // Confirm — send password via UART
        const char *pwd = lv_textarea_get_text(self->m_password_textarea);
        if (pwd && pwd[0] != '\0') {
            UARTLink::instance().sendCmdPassword(pwd);
            ESP_LOGI(TAG, "Password confirmed and sent: %s", pwd);
        }
        self->closePasswordDialog();
    } else if (strcmp(txt, LV_SYMBOL_BACKSPACE) == 0) {
        // Delete last character
        lv_textarea_delete_char(self->m_password_textarea);
    } else {
        // Digit
        lv_textarea_add_text(self->m_password_textarea, txt);
    }
}

void UIDashboard::passwordCancelHandler(lv_event_t *e)
{
    auto *self = (UIDashboard *)lv_event_get_user_data(e);
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        self->closePasswordDialog();
    }
}

} // namespace ui
