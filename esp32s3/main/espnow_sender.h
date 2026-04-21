#pragma once
#include "esp_err.h"
#include "esp_mac.h"
#include <stdint.h>
#include <stddef.h>

esp_err_t espnow_sender_init(void);
esp_err_t espnow_sender_send(const uint8_t *peer_mac, const uint8_t *data, size_t len);
