#pragma once

#include "esp_err.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ELEVATOR_FLOOR_UNKNOWN = 0,
    ELEVATOR_FLOOR_UP,
    ELEVATOR_FLOOR_DOWN,
} elevator_floor_t;

/* PIN_A = GPIO21 (楼上信号), PIN_B = GPIO1 (楼下信号) */
#define ELEVATOR_PIN_A  21
#define ELEVATOR_PIN_B  1

esp_err_t elevator_ctrl_init(void);
esp_err_t elevator_go_up(char *reply, size_t reply_size);
esp_err_t elevator_go_down(char *reply, size_t reply_size);
elevator_floor_t elevator_get_floor(void);

#ifdef __cplusplus
}
#endif
