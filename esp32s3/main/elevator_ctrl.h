#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ELEVATOR_PIN_A  21
#define ELEVATOR_PIN_B  1

#define ELEVATOR_FLOORS     4
#define ELEVATOR_MS_PER_FLOOR 1800  // 每层运行时间(ms)

typedef enum {
    ELEVATOR_CMD_FLOOR_1 = 1,
    ELEVATOR_CMD_FLOOR_2 = 2,
    ELEVATOR_CMD_FLOOR_3 = 3,
    ELEVATOR_CMD_FLOOR_4 = 4,
} elevator_cmd_t;

esp_err_t elevator_ctrl_init(void);
esp_err_t elevator_cmd_send(elevator_cmd_t cmd);
int elevator_get_current_floor(void);

typedef void (*elevator_floor_change_cb_t)(int floor);
void elevator_set_floor_change_callback(elevator_floor_change_cb_t cb);

#ifdef __cplusplus
}
#endif
