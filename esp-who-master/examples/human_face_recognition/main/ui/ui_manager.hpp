#pragma once
#include "lvgl.h"
#include "who_app.hpp"
#include "who_frame_cap.hpp"
#include "who_recognition_app_lcd.hpp"
#include "webrtc/webrtc.h"
#include "ui_call.hpp"

namespace ui {

class UIBootScreen;
class UIDashboard;

enum class UIState { BOOT, DASHBOARD, FACE_ID, CALL, RECOVERING };
enum class PendingAction { NONE, START_CALL };

class UIManager {
public:
    UIManager();
    void init(who::frame_cap::WhoFrameCap *frame_cap);
    void run();

private:
    UIState         m_state;
    PendingAction   m_pending_action;
    bool            m_auto_ring;
    lv_obj_t       *m_boot_screen_obj;
    lv_obj_t       *m_dashboard_screen_obj;
    lv_obj_t       *m_face_id_screen_obj;
    lv_obj_t       *m_call_screen_obj;
    lv_obj_t       *m_back_btn;

    UIBootScreen   *m_boot;
    UIDashboard    *m_dashboard;
    UICallScreen   *m_call;
    who::app::WhoRecognitionAppLCD *m_face_id_app;

    void switchToBoot();
    void switchToDashboard();
    void switchToFaceID();
    void switchBackFromFaceID();
    void switchToCall();
    void onWebRTCState(webrtc::CallState state);
    void startRecovering();
    void finishRecovering();

    static void faceIdBtnHandler(lv_event_t *e);
    static void backBtnHandler(lv_event_t *e);
    static void recoveryTimerCb(lv_timer_t *t);
};

} // namespace ui
