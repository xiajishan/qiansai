#include "ui_manager.hpp"
#include "ui_boot.hpp"
#include "ui_dashboard.hpp"
#include "ui_colors.hpp"
#include "ui_uart.hpp"
#include "who_yield2idle.hpp"
#include "bsp/esp-bsp.h"
#include "esp_task_wdt.h"
#include "esp_log.h"

static const char *TAG = "UIManager";

namespace ui {

UIManager::UIManager()
    : m_state(UIState::BOOT),
      m_boot_screen_obj(nullptr), m_dashboard_screen_obj(nullptr),
      m_face_id_screen_obj(nullptr), m_back_btn(nullptr),
      m_boot(nullptr), m_dashboard(nullptr), m_face_id_app(nullptr)
{}

void UIManager::init(who::frame_cap::WhoFrameCap *frame_cap)
{
    // ================================================================
    // CRITICAL ORDER: Display must be initialized BEFORE any LVGL calls
    // because lv_init() is called inside bsp_display_start_with_config.
    // Creating LVGL objects or screens before lv_init() corrupts state
    // and causes lv_obj_create() to hang forever.
    // ================================================================

    ESP_LOGI(TAG, "Step 1: Init display + face recognition (this may take a while)...");
    esp_task_wdt_reset();

    // WhoRecognitionAppLCD → WhoFrameLCDDisp → WhoLCD → bsp_display_start_with_config
    // This initializes LVGL (lv_init) and creates the default screen.
    // All face recognition LVGL objects (canvas, label, buttons) go to default screen.
    m_face_id_app = new who::app::WhoRecognitionAppLCD(frame_cap);
    ESP_LOGI(TAG, "Step 1 done: display initialized, face app created");

    // Save the default screen (which has face recognition objects on it)
    m_face_id_screen_obj = lv_screen_active();
    ESP_LOGI(TAG, "face_id_screen saved: %p", (void*)m_face_id_screen_obj);

    m_face_id_app->run();   // start FreeRTOS tasks (camera, detect, recognition)
    m_face_id_app->pause(); // pause them — start in dashboard
    ESP_LOGI(TAG, "Recognition tasks started then paused");

    esp_task_wdt_reset();

    // Step 2: Create dashboard on a new screen
    ESP_LOGI(TAG, "Step 2: Creating dashboard...");
    m_dashboard_screen_obj = lv_obj_create(NULL);
    lv_screen_load(m_dashboard_screen_obj);
    m_dashboard = new UIDashboard(std::bind(&UIManager::switchToFaceID, this));
    m_dashboard_screen_obj = m_dashboard->getScreen();
    ESP_LOGI(TAG, "Step 2 done: dashboard created, screen=%p", (void*)m_dashboard_screen_obj);

    esp_task_wdt_reset();

    // Step 3: Create boot screen
    ESP_LOGI(TAG, "Step 3: Creating boot screen...");
    m_boot_screen_obj = lv_obj_create(NULL);
    lv_screen_load(m_boot_screen_obj);
    m_boot = new UIBootScreen(std::bind(&UIManager::switchToDashboard, this));
    m_boot_screen_obj = m_boot->getScreen();
    ESP_LOGI(TAG, "Step 3 done: boot screen created, screen=%p", (void*)m_boot_screen_obj);

    esp_task_wdt_reset();

    // Step 4: Show boot animation
    ESP_LOGI(TAG, "Step 4: Starting boot animation...");
    switchToBoot();
    ESP_LOGI(TAG, "Init complete.");
}

void UIManager::run()
{
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void UIManager::switchToBoot()
{
    ESP_LOGI(TAG, "switchToBoot");
    m_state = UIState::BOOT;
    lv_screen_load(m_boot_screen_obj);
    m_boot->start();
}

void UIManager::switchToDashboard()
{
    // Init UART once after boot animation is done and display is stable
    static bool uart_inited = false;
    if (!uart_inited) {
        UARTLink::instance().init();
        uart_inited = true;
    }

    ESP_LOGI(TAG, "switchToDashboard");
    m_state = UIState::DASHBOARD;
    lv_screen_load(m_dashboard_screen_obj);
    m_dashboard->activate();
}

void UIManager::switchToFaceID()
{
    if (m_state != UIState::DASHBOARD) {
        ESP_LOGW(TAG, "switchToFaceID ignored: not in DASHBOARD state");
        return;
    }
    ESP_LOGI(TAG, "switchToFaceID");
    m_state = UIState::FACE_ID;
    m_dashboard->deactivate();
    lv_screen_load(m_face_id_screen_obj);

    m_face_id_app->resume();

    bsp_display_lock(0);
    m_back_btn = lv_button_create(lv_screen_active());
    lv_obj_set_style_bg_color(m_back_btn, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m_back_btn, LV_OPA_70, LV_PART_MAIN);
    lv_obj_set_style_border_width(m_back_btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(m_back_btn, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_radius(m_back_btn, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(m_back_btn, 10, LV_PART_MAIN);
    lv_obj_align(m_back_btn, LV_ALIGN_TOP_LEFT, 20, 20);

    lv_obj_t *back_label = lv_label_create(m_back_btn);
    lv_label_set_text(back_label, LV_SYMBOL_LEFT " BACK");
    lv_obj_set_style_text_color(back_label, UI_CYAN, LV_PART_MAIN);
    lv_obj_set_style_text_font(back_label, UI_FONT_SMALL, LV_PART_MAIN);
    lv_obj_center(back_label);

    lv_obj_add_event_cb(m_back_btn, backBtnHandler, LV_EVENT_CLICKED, this);
    bsp_display_unlock();
    ESP_LOGI(TAG, "Face ID mode active");
}

void UIManager::switchBackFromFaceID()
{
    if (m_state != UIState::FACE_ID) {
        ESP_LOGW(TAG, "switchBackFromFaceID ignored: not in FACE_ID state");
        return;
    }
    ESP_LOGI(TAG, "switchBackFromFaceID");

    bsp_display_lock(0);
    lv_obj_del(m_back_btn);
    m_back_btn = nullptr;
    bsp_display_unlock();

    m_face_id_app->pause();
    switchToDashboard();
}

void UIManager::faceIdBtnHandler(lv_event_t *e)
{
    auto *self = (UIManager *)lv_event_get_user_data(e);
    self->switchToFaceID();
}

void UIManager::backBtnHandler(lv_event_t *e)
{
    auto *self = (UIManager *)lv_event_get_user_data(e);
    self->switchBackFromFaceID();
}

} // namespace ui
