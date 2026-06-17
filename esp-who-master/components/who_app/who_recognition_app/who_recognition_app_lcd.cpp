#include "who_recognition_app_lcd.hpp"
#include "who_recognition_button.hpp"
#include "human_face_detect.hpp"
#include "who_lvgl_utils.hpp"
#include "who_yield2idle.hpp"
LV_FONT_DECLARE(montserrat_bold_20);
LV_FONT_DECLARE(montserrat_bold_26);

namespace who {
namespace app {

static const char *TAG = "WhoRecognitionAppLCD";

WhoRecognitionAppLCD *s_app_instance = nullptr;

WhoRecognitionAppLCD::WhoRecognitionAppLCD(frame_cap::WhoFrameCap *frame_cap) :
    WhoRecognitionAppBase(frame_cap),
    m_lcd_disp(new lcd_disp::WhoFrameLCDDisp("LCDDisp", frame_cap->get_last_node(), 1)),
    m_pw_dialog(nullptr),
    m_pw_textarea(nullptr),
    m_pw_btnm(nullptr),
    m_pw_pending_task(nullptr),
    m_pw_pending_event(0),
    m_face_match_sent(false)
{
    s_app_instance = this;
    WhoApp::add_task(m_lcd_disp);
    m_lcd_disp->set_lcd_disp_cb(std::bind(&WhoRecognitionAppLCD::lcd_disp_cb, this, std::placeholders::_1));

    char db_path[64];
#if CONFIG_DB_FATFS_FLASH
    snprintf(db_path, sizeof(db_path), "%s/face.db", CONFIG_SPIFLASH_MOUNT_POINT);
#elif CONFIG_DB_SPIFFS
    snprintf(db_path, sizeof(db_path), "%s/face.db", CONFIG_BSP_SPIFFS_MOUNT_POINT);
#else
    snprintf(db_path, sizeof(db_path), "%s/face.db", CONFIG_BSP_SD_MOUNT_POINT);
#endif
    m_recognition->set_recognizer(new HumanFaceRecognizer(
        db_path, static_cast<HumanFaceFeat::model_type_t>(CONFIG_DEFAULT_HUMAN_FACE_FEAT_MODEL), false));
    m_recognition->set_detect_model(
        new HumanFaceDetect(static_cast<HumanFaceDetect::model_type_t>(CONFIG_DEFAULT_HUMAN_FACE_DETECT_MODEL), false));

    bsp_display_lock(0);
    m_label = create_lvgl_label("", &montserrat_bold_26);
    const lv_font_t *font = lv_obj_get_style_text_font(m_label, LV_PART_MAIN);
    lv_obj_align(m_label, LV_ALIGN_TOP_MID, 0, font->line_height);
    bsp_display_unlock();

#if CONFIG_IDF_TARGET_ESP32S3
    int disp_n_frames = 60;
#elif CONFIG_IDF_TARGET_ESP32P4
    int disp_n_frames = 30;
#endif

    auto recognition_task = m_recognition->get_recognition_task();
    auto detect_task = m_recognition->get_detect_task();
#if defined(BSP_BOARD_ESP32_S3_EYE) || defined(BSP_BOARD_ESP32_S3_KORVO_2)
    m_recognition_button =
        button::get_recognition_button(button::recognition_button_type_t::PHYSICAL, recognition_task);
#elif defined(BSP_BOARD_ESP32_P4_FUNCTION_EV_BOARD)
    m_recognition_button = button::get_recognition_button(button::recognition_button_type_t::LVGL, recognition_task);
#else
    m_recognition_button =
        button::get_recognition_button(button::recognition_button_type_t::PHYSICAL, recognition_task);
#endif
    // Setup password gate on the LVGL button (P4 uses LVGL buttons)
#if defined(BSP_BOARD_ESP32_P4_FUNCTION_EV_BOARD)
    auto *lvgl_btn = static_cast<button::WhoRecognitionButtonLVGL *>(m_recognition_button);
    lvgl_btn->set_permission_check(
        [this](task::WhoTask *task, EventBits_t event) {
            showPasswordDialog(task, event);
        }
    );
#endif

    m_text_result_lcd_disp = new lcd_disp::WhoTextResultLCDDisp(recognition_task, m_label, disp_n_frames);
    m_detect_result_lcd_disp =
        new lcd_disp::WhoDetectResultLCDDisp(detect_task, m_lcd_disp->get_canvas(), {{255, 0, 0}});
    recognition_task->set_recognition_result_cb(
        std::bind(&WhoRecognitionAppLCD::recognition_result_cb, this, std::placeholders::_1));
    recognition_task->set_detect_result_cb(
        std::bind(&WhoRecognitionAppLCD::detect_result_cb, this, std::placeholders::_1));
    recognition_task->set_cleanup_func(std::bind(&WhoRecognitionAppLCD::recognition_cleanup, this));
    detect_task->set_detect_result_cb(std::bind(&WhoRecognitionAppLCD::detect_result_cb, this, std::placeholders::_1));
    detect_task->set_cleanup_func(std::bind(&WhoRecognitionAppLCD::detect_cleanup, this));
}

WhoRecognitionAppLCD::~WhoRecognitionAppLCD()
{
    closePasswordDialog();
    delete m_recognition_button;
    delete m_text_result_lcd_disp;
    delete m_detect_result_lcd_disp;
    bsp_display_lock(0);
    lv_obj_del(m_label);
    bsp_display_unlock();
    s_app_instance = nullptr;
}

bool WhoRecognitionAppLCD::run()
{
    bool ret = WhoYield2Idle::get_instance()->run();
    for (const auto &frame_cap_node : m_frame_cap->get_all_nodes()) {
        ret &= frame_cap_node->run(4096, 2, 0);
    }
    ret &= m_lcd_disp->run(2560, 2, 0);
    ret &= m_recognition->get_detect_task()->run(3584, 2, 1);
    ret &= m_recognition->get_recognition_task()->run(3584, 2, 1);
    return ret;
}

void WhoRecognitionAppLCD::recognition_result_cb(const std::string &result)
{
    m_text_result_lcd_disp->save_text_result(result);

    // Fire face match callback on known face (debounced: once per recognition session)
    if (result.rfind("id:", 0) == 0) {
        if (!m_face_match_sent && m_face_match_cb) {
            m_face_match_cb();
            m_face_match_sent = true;
        }
    } else if (result == "who?") {
        m_face_match_sent = false;  // reset when face lost, allow re-fire
    }
}

void WhoRecognitionAppLCD::detect_result_cb(const detect::WhoDetect::result_t &result)
{
    m_detect_result_lcd_disp->save_detect_result(result);
}

void WhoRecognitionAppLCD::lcd_disp_cb(who::cam::cam_fb_t *fb)
{
    m_detect_result_lcd_disp->lcd_disp_cb(fb);
    m_text_result_lcd_disp->lcd_disp_cb(fb);
}

void app::WhoRecognitionAppLCD::recognition_cleanup()
{
    m_text_result_lcd_disp->cleanup();
}

void app::WhoRecognitionAppLCD::detect_cleanup()
{
    m_detect_result_lcd_disp->cleanup();
}

// ============ Password Dialog ============

void WhoRecognitionAppLCD::showPasswordDialog(task::WhoTask *task, EventBits_t event)
{
    if (m_pw_dialog) return; // already open

    m_pw_pending_task = task;
    m_pw_pending_event = event;

    // Full-screen scrim (click to cancel)
    m_pw_dialog = lv_obj_create(lv_screen_active());
    lv_obj_set_size(m_pw_dialog, 1024, 600);
    lv_obj_set_pos(m_pw_dialog, 0, 0);
    lv_obj_set_style_bg_color(m_pw_dialog, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_pw_dialog, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_pw_dialog, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(m_pw_dialog, pwCancelHandler, LV_EVENT_CLICKED, this);

    // Card
    lv_obj_t *card = lv_obj_create(m_pw_dialog);
    lv_obj_set_size(card, 420, 480);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x0a1628), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(0x00e5ff), LV_PART_MAIN);
    lv_obj_set_style_radius(card, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 20, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    // Title
    lv_obj_t *title = lv_label_create(card);
    lv_label_set_text(title, "ENTER PASSWORD");
    lv_obj_set_style_text_color(title, lv_color_hex(0x00e5ff), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &montserrat_bold_20, LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    // Close button (X)
    lv_obj_t *close_btn = lv_button_create(card);
    lv_obj_set_size(close_btn, 36, 36);
    lv_obj_align(close_btn, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_set_style_bg_color(close_btn, lv_color_hex(0x330011), LV_PART_MAIN);
    lv_obj_set_style_radius(close_btn, 6, LV_PART_MAIN);
    lv_obj_add_event_cb(close_btn, pwCancelHandler, LV_EVENT_CLICKED, this);
    lv_obj_t *close_lbl = lv_label_create(close_btn);
    lv_label_set_text(close_lbl, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_color(close_lbl, lv_color_hex(0xff003c), LV_PART_MAIN);
    lv_obj_center(close_lbl);

    // Password display (textarea, password mode)
    m_pw_textarea = lv_textarea_create(card);
    lv_obj_set_size(m_pw_textarea, 376, 52);
    lv_obj_align(m_pw_textarea, LV_ALIGN_TOP_MID, 0, 50);
    lv_textarea_set_password_mode(m_pw_textarea, true);
    lv_textarea_set_one_line(m_pw_textarea, true);
    lv_textarea_set_max_length(m_pw_textarea, 16);
    lv_obj_set_style_bg_color(m_pw_textarea, lv_color_hex(0x030811), LV_PART_MAIN);
    lv_obj_set_style_border_color(m_pw_textarea, lv_color_hex(0x004455), LV_PART_MAIN);
    lv_obj_set_style_border_width(m_pw_textarea, 1, LV_PART_MAIN);
    lv_obj_set_style_text_color(m_pw_textarea, lv_color_hex(0x00e5ff), LV_PART_MAIN);
    lv_obj_set_style_text_font(m_pw_textarea, &montserrat_bold_26, LV_PART_MAIN);
    lv_obj_set_style_radius(m_pw_textarea, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_left(m_pw_textarea, 16, LV_PART_MAIN);
    lv_textarea_set_text(m_pw_textarea, "");
    lv_obj_remove_flag(m_pw_textarea, LV_OBJ_FLAG_CLICKABLE);

    // Button matrix keypad: 4 rows x 3 cols
    static const char *keypad_map[] = {
        "1", "2", "3", "\n",
        "4", "5", "6", "\n",
        "7", "8", "9", "\n",
        LV_SYMBOL_BACKSPACE, "0", LV_SYMBOL_OK, "\n",
        ""
    };

    m_pw_btnm = lv_buttonmatrix_create(card);
    lv_buttonmatrix_set_map(m_pw_btnm, keypad_map);
    lv_obj_set_size(m_pw_btnm, 376, 280);
    lv_obj_align(m_pw_btnm, LV_ALIGN_BOTTOM_MID, 0, 0);

    lv_obj_set_style_pad_all(m_pw_btnm, 6, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_pw_btnm, LV_OPA_TRANSP, LV_PART_MAIN);

    lv_obj_set_style_bg_color(m_pw_btnm, lv_color_hex(0x003344), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(m_pw_btnm, LV_OPA_50, LV_PART_ITEMS);
    lv_obj_set_style_text_color(m_pw_btnm, lv_color_hex(0x00e5ff), LV_PART_ITEMS);
    lv_obj_set_style_text_font(m_pw_btnm, &montserrat_bold_20, LV_PART_ITEMS);
    lv_obj_set_style_radius(m_pw_btnm, 6, LV_PART_ITEMS);
    lv_obj_set_style_border_width(m_pw_btnm, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(m_pw_btnm, lv_color_hex(0x004455), LV_PART_ITEMS);

    lv_obj_add_event_cb(m_pw_btnm, pwDigitHandler, LV_EVENT_VALUE_CHANGED, this);

    ESP_LOGI(TAG, "Password dialog opened for event=0x%lx", (unsigned long)event);
}

void WhoRecognitionAppLCD::closePasswordDialog()
{
    if (m_pw_dialog) {
        lv_obj_del(m_pw_dialog);
        m_pw_dialog = nullptr;
        m_pw_textarea = nullptr;
        m_pw_btnm = nullptr;
        m_pw_pending_task = nullptr;
        m_pw_pending_event = 0;
    }
}

void WhoRecognitionAppLCD::onPasswordGranted()
{
    if (m_pw_pending_task) {
        xEventGroupSetBits(m_pw_pending_task->get_event_group(), m_pw_pending_event);
        ESP_LOGI(TAG, "Password OK, granted event=0x%lx", (unsigned long)m_pw_pending_event);
    }
}

void WhoRecognitionAppLCD::pwDigitHandler(lv_event_t *e)
{
    auto *self = s_app_instance;
    if (!self) return;

    lv_obj_t *btnm = lv_event_get_target_obj(e);
    uint32_t btn_id = lv_buttonmatrix_get_selected_button(btnm);
    const char *txt = lv_buttonmatrix_get_button_text(btnm, btn_id);

    if (!txt) return;

    if (strcmp(txt, LV_SYMBOL_OK) == 0) {
        const char *pwd = lv_textarea_get_text(self->m_pw_textarea);
        if (pwd && strcmp(pwd, "123") == 0) {
            self->onPasswordGranted();
            self->closePasswordDialog();
        } else {
            // Wrong password — show error on label
            lv_textarea_set_text(self->m_pw_textarea, "");
            lv_label_set_text(self->m_label, "Wrong password");
        }
    } else if (strcmp(txt, LV_SYMBOL_BACKSPACE) == 0) {
        lv_textarea_delete_char(self->m_pw_textarea);
    } else {
        lv_textarea_add_text(self->m_pw_textarea, txt);
    }
}

void WhoRecognitionAppLCD::pwCancelHandler(lv_event_t *e)
{
    auto *self = s_app_instance;
    if (!self) return;
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        self->closePasswordDialog();
    }
}

} // namespace app
} // namespace who
