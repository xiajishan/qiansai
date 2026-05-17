#include "frame_cap_pipeline.hpp"
#include "who_spiflash_fatfs.hpp"
#include "ui/ui_manager.hpp"
#include "esp_log.h"

static const char *TAG = "app_main";

using namespace who::frame_cap;
using namespace ui;

extern "C" void app_main(void)
{
    vTaskPrioritySet(xTaskGetCurrentTaskHandle(), 5);
    ESP_LOGI(TAG, "=== Smart Elevator Control Panel Start ===");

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

    UIManager ui;
    ui.init(frame_cap);
    ui.run();
}
