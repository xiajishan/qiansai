#include "ui_manager.hpp"
#include "ui_boot.hpp"
#include "ui_dashboard.hpp"
#include "ui_colors.hpp"
#include "ui_uart.hpp"
#include "who_yield2idle.hpp"
#include "bsp/esp-bsp.h"
#include "esp_task_wdt.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "webrtc/webrtc.h"
#include "webrtc/common.h"
#include "webrtc/settings.h"
#include "media_lib_os.h"
#include "network.h"

using namespace webrtc;

static const char *TAG = "UIManager";

namespace ui {

UIManager::UIManager()
    : m_state(UIState::BOOT),
      m_pending_action(PendingAction::NONE),
      m_auto_ring(false),
      m_boot_screen_obj(nullptr), m_dashboard_screen_obj(nullptr),
      m_face_id_screen_obj(nullptr), m_call_screen_obj(nullptr),
      m_back_btn(nullptr),
      m_boot(nullptr), m_dashboard(nullptr), m_call(nullptr),
      m_face_id_app(nullptr)
{}

void UIManager::init(who::frame_cap::WhoFrameCap *frame_cap)
{
    ESP_LOGI(TAG, "Step 1: Init display + face recognition...");
    esp_task_wdt_reset();

    m_face_id_app = new who::app::WhoRecognitionAppLCD(frame_cap);
    m_face_id_screen_obj = lv_screen_active();

    m_face_id_app->run();
    m_face_id_app->pause();

    // Register face match → UART callback (debounced: once per recognition session)
    m_face_id_app->set_face_match_callback([]() {
        UARTLink::instance().sendFaceMatch();
    });

    // Init audio codec (ES8311) — independent of camera/display
    ESP_LOGI(TAG, "Step 1b: Init audio codec...");
    WebRTCCall::instance().init();

    esp_task_wdt_reset();

    // Step 2: Dashboard
    ESP_LOGI(TAG, "Step 2: Creating dashboard...");
    m_dashboard_screen_obj = lv_obj_create(NULL);
    lv_screen_load(m_dashboard_screen_obj);
    m_dashboard = new UIDashboard(std::bind(&UIManager::switchToFaceID, this));

    m_dashboard->setDangerCallback([this]() {
        m_pending_action = PendingAction::START_CALL;
    });

    m_dashboard->setDangerHighCallback([this]() {
        m_auto_ring = true;
        m_pending_action = PendingAction::START_CALL;
    });

    m_dashboard_screen_obj = m_dashboard->getScreen();

    esp_task_wdt_reset();

    // Step 3: Boot screen
    ESP_LOGI(TAG, "Step 3: Creating boot screen...");
    m_boot_screen_obj = lv_obj_create(NULL);
    lv_screen_load(m_boot_screen_obj);
    m_boot = new UIBootScreen(std::bind(&UIManager::switchToDashboard, this));
    m_boot_screen_obj = m_boot->getScreen();

    esp_task_wdt_reset();

    // Step 4: Show boot animation
    ESP_LOGI(TAG, "Step 4: Starting boot animation...");
    switchToBoot();

    WebRTCCall::instance().setStateCallback(
        [this](CallState s) { onWebRTCState(s); }
    );

    ESP_LOGI(TAG, "Init complete.");
}

void UIManager::run()
{
    while (true) {
        if (m_pending_action == PendingAction::START_CALL) {
            m_pending_action = PendingAction::NONE;
            switchToCall();
        }

        if (m_state == UIState::CALL) {
            WebRTCCall::instance().query();
        }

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

void UIManager::switchToCall()
{
    if (m_state != UIState::DASHBOARD) {
        ESP_LOGW(TAG, "switchToCall ignored: not in DASHBOARD state");
        return;
    }
    ESP_LOGI(TAG, "switchToCall: joining room...");
    m_dashboard->deactivate();
    m_state = UIState::CALL;

    // Pause ESP-WHO
    m_face_id_app->pause();

    // Generate room and join
    static int call_seq = 0;
    char room_id[32];
    uint8_t mac[6];
    network_get_mac(mac);
    snprintf(room_id, sizeof(room_id), "esp_%02x%02x%02x_%d",
             mac[3], mac[4], mac[5], call_seq++);
    char room_url[128];
    snprintf(room_url, sizeof(room_url), "https://webrtc.espressif.com/join/%s", room_id);

    auto &webrtc = WebRTCCall::instance();
    if (!webrtc.joinRoom(room_url, room_id)) {
        ESP_LOGE(TAG, "Failed to join room, recovering...");
        startRecovering();
        return;
    }

    // Show call screen with RING button
    m_call = new UICallScreen();
    m_call->setEndCallback([this]() { startRecovering(); });
    m_call->setRingCallback([&webrtc]() { webrtc.sendRing(); });
    m_call->show(room_id);
    m_call_screen_obj = m_call->getScreen();
    lv_screen_load(m_call_screen_obj);

    ESP_LOGI(TAG, "Call screen active, room=%s", room_id);
}

void UIManager::onWebRTCState(CallState state)
{
    ESP_LOGI(TAG, "WebRTC state: %d", (int)state);

    switch (state) {
    case CallState::CONNECTED:
        if (m_call) {
            bsp_display_lock(0);
            m_call->setStatus(1);
            bsp_display_unlock();
        }
        if (m_auto_ring) {
            m_auto_ring = false;
            ESP_LOGI(TAG, "Auto-ring triggered by DANGER-HIGH");
            WebRTCCall::instance().sendRing();
        }
        break;
    case CallState::DISCONNECTED:
        if (m_call) {
            bsp_display_lock(0);
            m_call->setStatus(2);
            bsp_display_unlock();
        }
        media_lib_thread_sleep(1500);
        startRecovering();
        break;
    default:
        break;
    }
}

void UIManager::startRecovering()
{
    if (m_state == UIState::RECOVERING) {
        ESP_LOGW(TAG, "Already recovering, ignoring");
        return;
    }
    ESP_LOGI(TAG, "startRecovering");
    m_state = UIState::RECOVERING;

    WebRTCCall::instance().stop();

    if (m_call) {
        m_call->cleanup();
        delete m_call;
        m_call = nullptr;
    }

    lv_screen_load(m_dashboard_screen_obj);
    m_dashboard->showRecovering();

    bsp_display_lock(0);
    lv_timer_create(recoveryTimerCb, 4000, this);
    bsp_display_unlock();

    ESP_LOGI(TAG, "Recovering — will resume in 4 seconds...");
}

void UIManager::finishRecovering()
{
    ESP_LOGI(TAG, "finishRecovering");
    m_dashboard->hideRecovering();
    m_face_id_app->resume();
    m_state = UIState::DASHBOARD;
    m_dashboard->activate();
    ESP_LOGI(TAG, "System recovered");
}

// ================================================================
// Event Handlers
// ================================================================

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

void UIManager::recoveryTimerCb(lv_timer_t *t)
{
    auto *self = (UIManager *)lv_timer_get_user_data(t);
    lv_timer_del(t);
    self->finishRecovering();
}

} // namespace ui
