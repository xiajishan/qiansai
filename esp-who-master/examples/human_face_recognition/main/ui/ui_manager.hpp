#pragma once
#include "lvgl.h"
#include "who_app.hpp"
#include "who_frame_cap.hpp"
#include "who_recognition_app_lcd.hpp"

namespace ui {

class UIBootScreen;
class UIDashboard;

enum class UIState { BOOT, DASHBOARD, FACE_ID };

class UIManager {
public:
    UIManager();
    void init(who::frame_cap::WhoFrameCap *frame_cap);
    void run();

private:
    UIState m_state;
    lv_obj_t *m_boot_screen_obj;
    lv_obj_t *m_dashboard_screen_obj;
    lv_obj_t *m_face_id_screen_obj;
    lv_obj_t *m_back_btn;

    UIBootScreen  *m_boot;
    UIDashboard   *m_dashboard;
    who::app::WhoRecognitionAppLCD *m_face_id_app;

    void switchToBoot();
    void switchToDashboard();
    void switchToFaceID();
    void switchBackFromFaceID();

    static void faceIdBtnHandler(lv_event_t *e);
    static void backBtnHandler(lv_event_t *e);
};

} // namespace ui
