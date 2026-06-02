#pragma once
#include "lvgl.h"
#include <functional>

namespace ui {

class UICallScreen {
public:
    UICallScreen();
    lv_obj_t *getScreen() { return m_screen; }

    void show(const char *room_id);
    void setStatus(int status); // 0=waiting, 1=connected, 2=disconnected
    void cleanup();
    void setEndCallback(std::function<void()> cb)  { m_on_end = cb; }
    void setRingCallback(std::function<void()> cb) { m_on_ring = cb; }

private:
    lv_obj_t   *m_screen;
    lv_obj_t   *m_title;
    lv_obj_t   *m_room_label;
    lv_obj_t   *m_status_label;
    lv_obj_t   *m_duration_label;
    lv_obj_t   *m_ring_btn;
    lv_timer_t *m_timer;
    uint32_t    m_start_time;
    bool        m_ring_sent = false;
    std::function<void()> m_on_end;
    std::function<void()> m_on_ring;

    static void timerCb(lv_timer_t *t);
    static void endBtnHandler(lv_event_t *e);
    static void ringBtnHandler(lv_event_t *e);
    void updateDuration();
};

} // namespace ui
