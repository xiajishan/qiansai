#include "fan/fan_ctrl.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include <stdbool.h>
#include <string.h>

static const char *TAG = "fan";

/* HIGH = fan off, LOW = fan on */
static bool s_fan_on = false;

bool fan_is_on(void)
{
    return s_fan_on;
}

esp_err_t fan_ctrl_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << FAN_PIN),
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

    /* Default: fan off (HIGH) */
    gpio_set_level(FAN_PIN, 1);
    s_fan_on = false;
    ESP_LOGI(TAG, "Fan ctrl init OK: PIN=%d (off)", FAN_PIN);
    return ESP_OK;
}

esp_err_t fan_turn_on(char *reply, size_t reply_size)
{
    if (s_fan_on) {
        snprintf(reply, reply_size, "风扇已处于开启状态，无需重复打开。");
        ESP_LOGI(TAG, "Fan already on, skip");
        return ESP_ERR_INVALID_STATE;
    }

    gpio_set_level(FAN_PIN, 0);
    s_fan_on = true;
    ESP_LOGI(TAG, "Fan ON: PIN%d LOW", FAN_PIN);
    snprintf(reply, reply_size, "已打开电梯通风系统。");
    return ESP_OK;
}

esp_err_t fan_turn_off(char *reply, size_t reply_size)
{
    if (!s_fan_on) {
        snprintf(reply, reply_size, "风扇当前已关闭。");
        ESP_LOGI(TAG, "Fan already off, skip");
        return ESP_ERR_INVALID_STATE;
    }

    gpio_set_level(FAN_PIN, 1);
    s_fan_on = false;
    ESP_LOGI(TAG, "Fan OFF: PIN%d HIGH", FAN_PIN);
    snprintf(reply, reply_size, "已关闭风扇。");
    return ESP_OK;
}
