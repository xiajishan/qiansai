#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── Feishu incoming webhook configuration ─────────────────────
 * 1. Create a bot in your Feishu group: Settings → Bots → Add Bot → Custom Bot
 * 2. Copy the webhook URL, extract the key part (after /hook/)
 * 3. Replace FEISHU_WEBHOOK_KEY below
 * Example: https://open.feishu.cn/open-apis/bot/v2/hook/abc123-def456
 *          → key is "abc123-def456"
 */
#define FEISHU_WEBHOOK_KEY  "YOUR_WEBHOOK_KEY_HERE"
#define FEISHU_WEBHOOK_URL  "https://open.feishu.cn/open-apis/bot/v2/hook/" FEISHU_WEBHOOK_KEY

/**
 * Send a text message to Feishu via incoming webhook.
 * Safe to call from any task; blocks for up to 5 seconds.
 * Returns ESP_OK on success (or if webhook is not configured).
 */
esp_err_t feishu_alert_send(const char *text);

#ifdef __cplusplus
}
#endif
