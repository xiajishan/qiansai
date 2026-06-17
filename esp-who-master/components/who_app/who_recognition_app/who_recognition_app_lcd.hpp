#pragma once
#include "who_detect_result_handle.hpp"
#include "who_frame_lcd_disp.hpp"
#include "who_recognition_app_base.hpp"
#include "who_text_result_handle.hpp"
#include <functional>

namespace who {
namespace app {
class WhoRecognitionAppLCD : public WhoRecognitionAppBase {
public:
    WhoRecognitionAppLCD(frame_cap::WhoFrameCap *frame_cap);
    ~WhoRecognitionAppLCD();
    bool run() override;

    // Callback fired when a known face is recognized (debounced: once per session)
    void set_face_match_callback(std::function<void()> cb) { m_face_match_cb = std::move(cb); }

protected:
    virtual void recognition_result_cb(const std::string &result);
    virtual void detect_result_cb(const detect::WhoDetect::result_t &result);
    virtual void lcd_disp_cb(who::cam::cam_fb_t *fb);
    virtual void recognition_cleanup();
    virtual void detect_cleanup();

private:
    lcd_disp::WhoFrameLCDDisp *m_lcd_disp;
    button::WhoRecognitionButton *m_recognition_button;
    lcd_disp::WhoTextResultLCDDisp *m_text_result_lcd_disp;
    lcd_disp::WhoDetectResultLCDDisp *m_detect_result_lcd_disp;
    lv_obj_t *m_label;

    // Password gate for enroll/delete
    lv_obj_t *m_pw_dialog;
    lv_obj_t *m_pw_textarea;
    lv_obj_t *m_pw_btnm;
    task::WhoTask *m_pw_pending_task;    // task whose event bit to set on success
    EventBits_t m_pw_pending_event;       // ENROLL or DELETE

    // Face match → UART notification
    std::function<void()> m_face_match_cb;
    bool m_face_match_sent;  // debounce: only fire once per recognition session

    void showPasswordDialog(task::WhoTask *task, EventBits_t event);
    void closePasswordDialog();
    void onPasswordGranted();
    static void pwDigitHandler(lv_event_t *e);
    static void pwCancelHandler(lv_event_t *e);
};
} // namespace app
} // namespace who
