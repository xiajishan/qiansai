#include "espnow_recv.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_now.h"
#include "driver/gpio.h"
#include "bus/message_bus.h"

#define TAG "espnow_recv"

/* State machine states */
typedef enum {
    STATE_SAFE = 0,     /* Safe state - no danger detected */
    STATE_DANGER = 1    /* Danger state - danger detected, waiting for clear */
} danger_state_t;

static volatile danger_state_t s_state = STATE_SAFE;
static SemaphoreHandle_t s_state_mutex = NULL;

static void recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (len < 1) return;

    ESP_LOGI(TAG, "rx from " MACSTR " data[0]=%c", MAC2STR(info->src_addr), data[0]);

    if (data[0] == '1') {
        /* Enter danger state */
        if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (s_state == STATE_SAFE) {
                s_state = STATE_DANGER;
                gpio_set_level(ESPNOW_CTRL_PIN, 1);
                ESP_LOGI(TAG, "State: SAFE -> DANGER, GPIO%d -> HIGH", ESPNOW_CTRL_PIN);

                /* Push to outbound bus — avoid calling HTTP from WiFi callback */
                mimi_msg_t alert = {0};
                strncpy(alert.channel, MIMI_CHAN_FEISHU, sizeof(alert.channel) - 1);
                strncpy(alert.chat_id, ESPNOW_FEISHU_CHAT_ID, sizeof(alert.chat_id) - 1);
                alert.content = strdup(ESPNOW_FEISHU_DANGER_MSG);
                if (alert.content) {
                    message_bus_push_outbound(&alert);
                    ESP_LOGI(TAG, "Queued Feishu alert");
                }
            } else {
                ESP_LOGI(TAG, "Already in DANGER state, ignoring '1'");
            }
            xSemaphoreGive(s_state_mutex);
        }
    } else if (data[0] == '0') {
        /* Clear danger state - only if currently in danger */
        if (xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (s_state == STATE_DANGER) {
                s_state = STATE_SAFE;
                gpio_set_level(ESPNOW_CTRL_PIN, 0);
                ESP_LOGI(TAG, "State: DANGER -> SAFE, GPIO%d -> LOW", ESPNOW_CTRL_PIN);

                /* Push to outbound bus — avoid calling HTTP from WiFi callback */
                mimi_msg_t clear = {0};
                strncpy(clear.channel, MIMI_CHAN_FEISHU, sizeof(clear.channel) - 1);
                strncpy(clear.chat_id, ESPNOW_FEISHU_CHAT_ID, sizeof(clear.chat_id) - 1);
                clear.content = strdup(ESPNOW_FEISHU_CLEAR_MSG);
                if (clear.content) {
                    message_bus_push_outbound(&clear);
                    ESP_LOGI(TAG, "Queued Feishu clear msg");
                }
            } else {
                ESP_LOGI(TAG, "Already in SAFE state, ignoring '0'");
            }
            xSemaphoreGive(s_state_mutex);
        }
    }
}

bool espnow_is_danger(void)
{
    bool danger = false;
    if (s_state_mutex != NULL && xSemaphoreTake(s_state_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        danger = (s_state == STATE_DANGER);
        xSemaphoreGive(s_state_mutex);
    }
    return danger;
}

esp_err_t espnow_recv_init(void)
{
    /* Create mutex for state protection */
    s_state_mutex = xSemaphoreCreateMutex();
    if (s_state_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create state mutex");
        return ESP_FAIL;
    }

    gpio_config_t io = {
        .pin_bit_mask = (1ULL << ESPNOW_CTRL_PIN),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_set_level(ESPNOW_CTRL_PIN, 0);

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_recv_cb(recv_cb));

    ESP_LOGI(TAG, "ESP-NOW receiver ready, ctrl pin=%d, initial state=SAFE", ESPNOW_CTRL_PIN);
    return ESP_OK;
}
