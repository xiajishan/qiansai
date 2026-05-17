#pragma once
#include "lvgl.h"
#include <functional>

namespace ui {

class UIDashboard {
public:
    UIDashboard(std::function<void()> on_face_id_click);
    lv_obj_t *getScreen() { return m_screen; }
    void activate();
    void deactivate();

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

    lv_timer_t *m_chart_timer;
    lv_timer_t *m_env_timer;
    lv_anim_t m_cabin_anim;

    int m_current_floor;
    int m_target_floor;
    bool m_is_moving;

    std::function<void()> m_on_face_id_click;

    void createLeftPanel(int x, int y, int w, int h);
    void createCenterPanel(int x, int y, int w, int h);
    void createRightPanel(int x, int y, int w, int h);

    void selectFloor(int floor);
    void updateStatusText(const char *text, lv_color_t color);
    void startCabinAnimation();
    void setBarValue(lv_obj_t *bar, lv_obj_t *label, int value, int max, const char *unit);

    static void floorBtnHandler(lv_event_t *e);
    static void faceIdClicked(lv_event_t *e);
    static void chartTimerCb(lv_timer_t *t);
    static void envTimerCb(lv_timer_t *t);
};

} // namespace ui
