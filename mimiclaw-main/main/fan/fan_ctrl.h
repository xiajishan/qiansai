#pragma once

#include "esp_err.h"
#include "esp_mac.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ESP32S3 bridge MAC — same as elevator_ctrl */
#ifndef ESP32S3_BRIDGE_MAC
#define ESP32S3_BRIDGE_MAC  {0xAC,0xA7,0x04,0x19,0xC5,0xA4}
#endif

esp_err_t fan_ctrl_init(void);
esp_err_t fan_send_on(char *reply, size_t reply_size);
esp_err_t fan_send_off(char *reply, size_t reply_size);

#ifdef __cplusplus
}
#endif
