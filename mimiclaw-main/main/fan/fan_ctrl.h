#pragma once

#include "esp_err.h"
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* FAN_GPIO = GPIO2 (free pin, not used by UART/servo/elevator) */
#define FAN_PIN  2

esp_err_t fan_ctrl_init(void);
esp_err_t fan_turn_on(char *reply, size_t reply_size);
esp_err_t fan_turn_off(char *reply, size_t reply_size);
bool fan_is_on(void);

#ifdef __cplusplus
}
#endif
