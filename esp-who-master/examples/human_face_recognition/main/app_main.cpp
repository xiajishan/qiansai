#include "frame_cap_pipeline.hpp"
#include "who_spiflash_fatfs.hpp"
#include "ui/ui_manager.hpp"
#include "esp_log.h"
#include "media_lib_adapter.h"
#include "media_lib_os.h"
#include "esp_capture.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_enc_default.h"
#include "webrtc/settings.h"
#include "webrtc/common.h"

static const char *TAG = "app_main";

using namespace who::frame_cap;
using namespace ui;

// ---------------------------------------------------------------
// WebRTC thread scheduler
// ---------------------------------------------------------------
static void thread_scheduler(const char *thread_name, media_lib_thread_cfg_t *schedule_cfg)
{
#ifdef WEBRTC_SUPPORT_OPUS
    if (strcmp(thread_name, "aenc_0") == 0) {
        schedule_cfg->stack_size = 40 * 1024;
        schedule_cfg->priority = 10;
        schedule_cfg->core_id = 1;
    } else if (strcmp(thread_name, "Adec") == 0) {
        schedule_cfg->stack_size = 40 * 1024;
        schedule_cfg->priority = 10;
        schedule_cfg->core_id = 1;
    }
#endif
    if (strcmp(thread_name, "AUD_SRC") == 0) {
        schedule_cfg->priority = 15;
    } else if (strcmp(thread_name, "pc_task") == 0) {
        schedule_cfg->stack_size = 25 * 1024;
        schedule_cfg->priority = 18;
        schedule_cfg->core_id = 1;
    }
}

static void capture_scheduler(const char *name, esp_capture_thread_schedule_cfg_t *schedule_cfg)
{
    media_lib_thread_cfg_t cfg = {
        .priority = schedule_cfg->priority,
        .core_id = schedule_cfg->core_id,
        .stack_size = schedule_cfg->stack_size,
    };
    schedule_cfg->stack_in_ext = true;
    thread_scheduler(name, &cfg);
    schedule_cfg->stack_size = cfg.stack_size;
    schedule_cfg->priority = cfg.priority;
    schedule_cfg->core_id = cfg.core_id;
}

static int network_event_handler(bool connected)
{
    if (connected) ESP_LOGI(TAG, "WiFi connected");
    else ESP_LOGW(TAG, "WiFi disconnected");
    return 0;
}

extern "C" void app_main(void)
{
    vTaskPrioritySet(xTaskGetCurrentTaskHandle(), 5);
    ESP_LOGI(TAG, "=== Smart Elevator Control Panel Start ===");

    media_lib_add_default_adapter();
    esp_capture_set_thread_scheduler(capture_scheduler);
    media_lib_thread_set_schedule_cb(thread_scheduler);

    // Register audio codecs (OPUS, etc.) for WebRTC
    esp_audio_dec_register_default();
    esp_audio_enc_register_default();

#if CONFIG_DB_FATFS_FLASH
    ESP_LOGI(TAG, "Mounting FATFS flash...");
    ESP_ERROR_CHECK(fatfs_flash_mount());
#elif CONFIG_DB_SPIFFS
    ESP_LOGI(TAG, "Mounting SPIFFS...");
    ESP_ERROR_CHECK(bsp_spiffs_mount());
#endif
#if CONFIG_DB_FATFS_SDCARD || CONFIG_HUMAN_FACE_DETECT_MODEL_IN_SDCARD || CONFIG_HUMAN_FACE_FEAT_MODEL_IN_SDCARD
    ESP_LOGI(TAG, "Mounting SD card...");
    ESP_ERROR_CHECK(bsp_sdcard_mount());
#endif

#ifdef BSP_BOARD_ESP32_S3_EYE
    ESP_ERROR_CHECK(bsp_leds_init());
    ESP_ERROR_CHECK(bsp_led_set(BSP_LED_GREEN, false));
#endif

#if CONFIG_IDF_TARGET_ESP32S3
    ESP_LOGI(TAG, "Creating DVP frame cap pipeline...");
    auto frame_cap = get_dvp_frame_cap_pipeline();
#elif CONFIG_IDF_TARGET_ESP32P4
    ESP_LOGI(TAG, "Creating MIPI CSI frame cap pipeline...");
    auto frame_cap = get_mipi_csi_frame_cap_pipeline();
#endif
    ESP_LOGI(TAG, "Frame cap pipeline ready");

    ESP_LOGI(TAG, "Starting WiFi...");
    network_init(WIFI_SSID, WIFI_PASSWORD, network_event_handler);

    UIManager ui;
    ui.init(frame_cap);
    ui.run();
}
