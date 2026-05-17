#pragma once
#include "lvgl.h"
#include <functional>

namespace ui {

class UIBootScreen {
public:
    UIBootScreen(std::function<void()> on_complete);
    lv_obj_t *getScreen() { return m_screen; }
    void start();

private:
    lv_obj_t *m_screen;
    lv_obj_t *m_chip_image;       // real 9th chip image (lv_image)
    lv_obj_t *m_typewriter_container;
    lv_obj_t *m_typewriter_label;
    lv_obj_t *m_slogan_en;
    lv_obj_t *m_log_label;
    lv_obj_t *m_progress_bar;
    lv_timer_t *m_anim_timer;
    int m_anim_step;
    int m_log_index;
    uint32_t m_start_time;

    std::function<void()> m_on_complete;

    void createChipImage(int x, int y);
    void createTypewriterText(int x, int y);
    void createTerminalArea(int x, int y, int w);
    void animStep0();   // fade in chip image
    void animStep1();   // start typewriter
    void animStep2();   // show EN slogan
    void animStep3();   // terminal logs (line by line)
    void animStep4();   // fade out
    void animStep5();   // cleanup
    static void animTimerCb(lv_timer_t *t);
};

} // namespace ui
