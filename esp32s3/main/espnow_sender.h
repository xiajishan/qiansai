#pragma once
#include "esp_err.h"
#include "esp_mac.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define PASSWORD_UNLOCK_PIN  GPIO_NUM_16   /* LED: LOW=locked, HIGH=unlocked */
#define PASSWORD_MAX_LEN     16

extern bool g_password_unlocked;           /* true after correct ESP-NOW password */

esp_err_t espnow_sender_init(void);
esp_err_t espnow_sender_send(const uint8_t *peer_mac, const uint8_t *data, size_t len);
bool espnow_check_password(const char *password);
void espnow_uart_unlock(void);
