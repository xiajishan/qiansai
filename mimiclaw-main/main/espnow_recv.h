#pragma once
#include "esp_err.h"
#include "esp_mac.h"
#include <stdbool.h>

/* GPIO pin that ESP-NOW commands will control (HIGH='1', LOW='0') */
#define ESPNOW_CTRL_PIN 48

/* Feishu chat_id to send alert to */
#define ESPNOW_FEISHU_CHAT_ID  "ou_bda914c932c87e0db63c50db9d2cfd4e"
#define ESPNOW_FEISHU_DANGER_MSG      "有电瓶车进入电梯"
#define ESPNOW_FEISHU_CLEAR_MSG       "状况已经解除"

#define ESPNOW_FEISHU_PASSWORD_OK_MSG   "密码正确"
#define ESPNOW_FEISHU_PASSWORD_FAIL_MSG "密码错误"

esp_err_t espnow_recv_init(void);

/**
 * Returns true if currently in danger state (received '1' but not yet cleared by '0')
 */
bool espnow_is_danger(void);

/**
 * Set the chat_id to use for password verification reply messages.
 * Called by agent loop before tool execution so the async ESP-NOW
 * callback knows where to send 'y'/'n' responses.
 */
void espnow_set_password_reply_target(const char *chat_id);
