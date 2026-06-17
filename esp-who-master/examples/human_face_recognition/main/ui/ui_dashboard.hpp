#pragma once
#include "lvgl.h"
#include "ui_uart.hpp"
#include <functional>

namespace ui {

class UIDashboard {
public:
    UIDashboard(std::function<void()> on_face_id_click);
    lv_obj_t *getScreen() { return m_screen; }
    void activate();
    void deactivate();

    // Called from UART RX task to update env values (int8)
    void setEnvTemp(int value);
    void setEnvHum(int value);
    void setEnvGas(int value);
    void setDangerLevel(int level); // 0=NORMAL, 1=WARNING, 2=DANGER

    void setDangerCallback(std::function<void()> cb) { m_on_danger = cb; }
    void setDangerHighCallback(std::function<void()> cb) { m_on_danger_high = cb; }
    void showRecovering();
    void hideRecovering();

private:
    lv_obj_t *m_screen;
    lv_obj_t *m_status_label;
    lv_obj_t *m_floor_btns[4];
    lv_obj_t *m_cabin;
    lv_obj_t *m_cabin_floor_text;
    lv_obj_t *m_dir_arrow;
    lv_obj_t *m_dir_speed;
    lv_obj_t *m_dir_container;
    lv_chart_t *m_chart;
    lv_chart_series_t *m_chart_series;
    lv_obj_t *m_temp_bar;
    lv_obj_t *m_temp_val;
    lv_obj_t *m_hum_bar;
    lv_obj_t *m_hum_val;
    lv_obj_t *m_gas_bar;
    lv_obj_t *m_gas_val;

    // Panels for danger-theme border coloring
    lv_obj_t *m_left_panel;
    lv_obj_t *m_shaft_panel;
    lv_obj_t *m_env_panel;
    lv_obj_t *m_ctrl_panel;

    // Control buttons for visual state
    lv_obj_t *m_btn_password;
    lv_obj_t *m_btn_password_icon;
    lv_obj_t *m_btn_password_label;
    lv_obj_t *m_btn_fan;
    lv_obj_t *m_btn_fan_icon;
    lv_obj_t *m_btn_fan_label;
    lv_obj_t *m_btn_alarm;

    lv_timer_t *m_chart_timer;
    lv_anim_t m_cabin_anim;
    lv_anim_t m_blink_anim;   // status-text blink on DANGER

    int m_current_floor;
    bool m_is_moving;
    bool m_fan_on;
    int m_danger_level; // 0=NORMAL, 1=WARNING, 2=DANGER

    // Password dialog
    lv_obj_t *m_password_dialog;
    lv_obj_t *m_password_textarea;
    lv_obj_t *m_password_btnm;
    int m_password_len;
    char m_password_buf[32];

    std::function<void()> m_on_face_id_click;
    std::function<void()> m_on_danger;
    std::function<void()> m_on_danger_high;
    lv_obj_t *m_recovering_overlay;

    void createLeftPanel(int x, int y, int w, int h);
    void createCenterPanel(int x, int y, int w, int h);
    void createRightPanel(int x, int y, int w, int h);

    void selectFloor(int floor, bool notify_s3 = true);
    void updateStatusText(const char *text, lv_color_t color);
    void startCabinAnimation();
    void setBarValue(lv_obj_t *bar, lv_obj_t *label, int value, int max, const char *unit);
    void applyDangerTheme();
    void toggleFan();
    void showPasswordDialog();
    void closePasswordDialog();

    static void floorBtnHandler(lv_event_t *e);
    static void faceIdClicked(lv_event_t *e);
    static void passwordClicked(lv_event_t *e);
    static void fanClicked(lv_event_t *e);
    static void alarmClicked(lv_event_t *e);
    static void chartTimerCb(lv_timer_t *t);
    static void passwordDigitHandler(lv_event_t *e);
    static void passwordCancelHandler(lv_event_t *e);
};

} // namespace ui
