#include "password/password_ctrl.h"
#include "elevator/elevator_ctrl.h"
#include "espnow_recv.h"

#include "esp_now.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "password";

static const uint8_t s_bridge_mac[6] = ESP32S3_BRIDGE_MAC;

static esp_err_t ensure_peer_registered(void)
{
    if (esp_now_is_peer_exist(s_bridge_mac)) return ESP_OK;

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, s_bridge_mac, 6);
    peer.channel = 0;
    peer.ifidx   = WIFI_IF_STA;
    peer.encrypt = false;

    esp_err_t ret = esp_now_add_peer(&peer);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "add bridge peer failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

esp_err_t password_ctrl_init(void)
{
    ESP_LOGI(TAG, "Password ctrl init OK (ESP-NOW mode), peer=" MACSTR, MAC2STR(s_bridge_mac));
    return ESP_OK;
}

esp_err_t password_send_unlock(const char *password, char *reply, size_t reply_size)
{
    if (!password || password[0] == '\0') {
        snprintf(reply, reply_size, "密码不能为空。");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = ensure_peer_registered();
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "ESP-NOW peer注册失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_now_send(s_bridge_mac, (uint8_t *)password, strlen(password));
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "发送密码指令失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Sent unlock password: %s to " MACSTR, password, MAC2STR(s_bridge_mac));
    snprintf(reply, reply_size, "已发送密码：%s，等待验证...", password);
    return ESP_OK;
}

esp_err_t password_send_change(const char *new_password, char *reply, size_t reply_size)
{
    if (!new_password || new_password[0] == '\0') {
        snprintf(reply, reply_size, "新密码不能为空。");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = ensure_peer_registered();
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "ESP-NOW peer注册失败: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Send "x" prefix + new password */
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "x%s", new_password);

    ret = esp_now_send(s_bridge_mac, (uint8_t *)cmd, strlen(cmd));
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "发送修改密码指令失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Sent change password: %s to " MACSTR, cmd, MAC2STR(s_bridge_mac));
    snprintf(reply, reply_size, "已发送修改密码指令：%s", new_password);
    return ESP_OK;
}
