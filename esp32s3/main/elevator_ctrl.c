#include "elevator_ctrl.h"
#include "espnow_sender.h"

#include <stdlib.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

static const char *TAG = "elevator";
static QueueHandle_t s_cmd_queue;
static int s_current_floor = 1;                  // 上电默认在1楼
static elevator_floor_change_cb_t s_floor_cb;    // 楼层变化回调

static void elevator_task(void *arg)
{
    elevator_cmd_t cmd;
    while (1) {
        if (xQueueReceive(s_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) continue;

        int target = (int)cmd;
        if (target < 1 || target > ELEVATOR_FLOORS) {
            ESP_LOGW(TAG, "invalid floor %d, ignore", target);
            continue;
        }
        if (target == s_current_floor) {
            ESP_LOGI(TAG, "already at floor %d, skip", target);
            continue;
        }

        int diff = target - s_current_floor;
        int duration_ms = abs(diff) * ELEVATOR_MS_PER_FLOOR;

        if (diff > 0) {
            ESP_LOGI(TAG, "UP: floor %d -> %d, PIN_A HIGH for %d ms", s_current_floor, target, duration_ms);
            gpio_set_level(ELEVATOR_PIN_A, 1);
            vTaskDelay(pdMS_TO_TICKS(duration_ms));
            gpio_set_level(ELEVATOR_PIN_A, 0);
        } else {
            ESP_LOGI(TAG, "DOWN: floor %d -> %d, PIN_B HIGH for %d ms", s_current_floor, target, duration_ms);
            gpio_set_level(ELEVATOR_PIN_B, 1);
            vTaskDelay(pdMS_TO_TICKS(duration_ms));
            gpio_set_level(ELEVATOR_PIN_B, 0);
        }

        s_current_floor = target;
        ESP_LOGI(TAG, "arrived at floor %d", s_current_floor);
        if (s_floor_cb) s_floor_cb(s_current_floor);
    }
}

esp_err_t elevator_ctrl_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << ELEVATOR_PIN_A) | (1ULL << ELEVATOR_PIN_B),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    gpio_set_level(ELEVATOR_PIN_A, 0);
    gpio_set_level(ELEVATOR_PIN_B, 0);

    s_cmd_queue = xQueueCreate(4, sizeof(elevator_cmd_t));
    xTaskCreate(elevator_task, "elevator", 8192, NULL, 5, NULL);

    ESP_LOGI(TAG, "Elevator ctrl init OK: PIN_A=%d PIN_B=%d", ELEVATOR_PIN_A, ELEVATOR_PIN_B);
    return ESP_OK;
}

esp_err_t elevator_cmd_send(elevator_cmd_t cmd)
{
    if (!g_password_unlocked) {
        ESP_LOGW(TAG, "elevator locked (password required), cmd %d ignored", cmd);
        return ESP_FAIL;
    }
    if (xQueueSend(s_cmd_queue, &cmd, 0) != pdTRUE) {
        ESP_LOGW(TAG, "elevator queue full, drop cmd %d", cmd);
        return ESP_FAIL;
    }
    return ESP_OK;
}

int elevator_get_current_floor(void)
{
    return s_current_floor;
}

void elevator_set_floor_change_callback(elevator_floor_change_cb_t cb)
{
    s_floor_cb = cb;
}
