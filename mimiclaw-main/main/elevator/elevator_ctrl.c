#include "elevator/elevator_ctrl.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "elevator";

static elevator_floor_t s_floor = ELEVATOR_FLOOR_UNKNOWN;

esp_err_t elevator_ctrl_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << ELEVATOR_PIN_A) | (1ULL << ELEVATOR_PIN_B),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "GPIO config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    gpio_set_level(ELEVATOR_PIN_A, 0);
    gpio_set_level(ELEVATOR_PIN_B, 0);

    s_floor = ELEVATOR_FLOOR_UNKNOWN;
    ESP_LOGI(TAG, "Elevator ctrl init OK: PIN_A=%d PIN_B=%d", ELEVATOR_PIN_A, ELEVATOR_PIN_B);
    return ESP_OK;
}

esp_err_t elevator_go_up(char *reply, size_t reply_size)
{
    if (s_floor == ELEVATOR_FLOOR_UP) {
        snprintf(reply, reply_size, "电梯当前已在楼上，无需等待。");
        ESP_LOGI(TAG, "Already at top floor, skip");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Elevator go UP: PIN_A HIGH, PIN_B LOW");
    gpio_set_level(ELEVATOR_PIN_A, 1);
    gpio_set_level(ELEVATOR_PIN_B, 0);

    vTaskDelay(pdMS_TO_TICKS(5000));

    gpio_set_level(ELEVATOR_PIN_A, 0);
    gpio_set_level(ELEVATOR_PIN_B, 0);
    ESP_LOGI(TAG, "Elevator go UP: pins restored LOW");

    s_floor = ELEVATOR_FLOOR_UP;
    snprintf(reply, reply_size, "已发送上楼等待信号，电梯将在楼上等待。");
    return ESP_OK;
}

esp_err_t elevator_go_down(char *reply, size_t reply_size)
{
    if (s_floor == ELEVATOR_FLOOR_DOWN) {
        snprintf(reply, reply_size, "电梯当前已在楼下，无需等待。");
        ESP_LOGI(TAG, "Already at bottom floor, skip");
        return ESP_ERR_INVALID_STATE;
    }

    ESP_LOGI(TAG, "Elevator go DOWN: PIN_A LOW, PIN_B HIGH");
    gpio_set_level(ELEVATOR_PIN_A, 0);
    gpio_set_level(ELEVATOR_PIN_B, 1);

    vTaskDelay(pdMS_TO_TICKS(5000));

    gpio_set_level(ELEVATOR_PIN_A, 0);
    gpio_set_level(ELEVATOR_PIN_B, 0);
    ESP_LOGI(TAG, "Elevator go DOWN: pins restored LOW");

    s_floor = ELEVATOR_FLOOR_DOWN;
    snprintf(reply, reply_size, "已发送下楼等待信号，电梯将在楼下等待。");
    return ESP_OK;
}

elevator_floor_t elevator_get_floor(void)
{
    return s_floor;
}
