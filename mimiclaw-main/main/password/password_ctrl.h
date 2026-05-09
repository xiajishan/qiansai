#pragma once

#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Initialize password control module.
 */
esp_err_t password_ctrl_init(void);

/**
 * Send password unlock command via ESP-NOW.
 * Sends the password string directly (e.g. "888").
 * Sets the ESP-NOW reply target before sending.
 *
 * @param password   Password string to send (digits only)
 * @param reply      Buffer to store response message
 * @param reply_size Size of reply buffer
 * @return ESP_OK on success
 */
esp_err_t password_send_unlock(const char *password, char *reply, size_t reply_size);

/**
 * Send password change command via ESP-NOW.
 * Sends "x" prefix + new password (e.g. "x999").
 * Sets the ESP-NOW reply target before sending.
 *
 * @param new_password New password string (digits only)
 * @param reply        Buffer to store response message
 * @param reply_size   Size of reply buffer
 * @return ESP_OK on success
 */
esp_err_t password_send_change(const char *new_password, char *reply, size_t reply_size);

#ifdef __cplusplus
}
#endif
