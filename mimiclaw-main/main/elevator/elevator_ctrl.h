#pragma once

#include "esp_err.h"
#include "esp_mac.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ESP32S3 bridge MAC — flash esp32s3 first, read MAC from serial log, then fill in */
#define ESP32S3_BRIDGE_MAC  {0xAC,0xA7,0x04,0x19,0xC5,0xA4}

/**
 * Initialize elevator control module.
 */
esp_err_t elevator_ctrl_init(void);

/**
 * Send elevator to target floor via ESP-NOW.
 * @param floor Target floor number (1-255)
 * @param reply Buffer to store response message
 * @param reply_size Size of reply buffer
 * @return ESP_OK on success, error code on failure
 */
esp_err_t elevator_go_to_floor(uint8_t floor, char *reply, size_t reply_size);

#ifdef __cplusplus
}
#endif
