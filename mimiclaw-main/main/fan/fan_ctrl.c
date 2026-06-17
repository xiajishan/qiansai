#include "fan/fan_ctrl.h"

#include "esp_now.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "fan";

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

esp_err_t fan_ctrl_init(void)
{
    ESP_LOGI(TAG, "Fan ctrl init OK (ESP-NOW mode), peer=" MACSTR, MAC2STR(s_bridge_mac));
    return ESP_OK;
}

esp_err_t fan_send_on(char *reply, size_t reply_size)
{
    esp_err_t ret = ensure_peer_registered();
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "ESP-NOW peer注册失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_now_send(s_bridge_mac, (uint8_t *)"fan-on", strlen("fan-on"));
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "发送风扇开启指令失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Sent fan-on to " MACSTR, MAC2STR(s_bridge_mac));
    snprintf(reply, reply_size, "已发送指令：风扇已开启。");
    return ESP_OK;
}

esp_err_t fan_send_off(char *reply, size_t reply_size)
{
    esp_err_t ret = ensure_peer_registered();
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "ESP-NOW peer注册失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = esp_now_send(s_bridge_mac, (uint8_t *)"fan-off", strlen("fan-off"));
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "发送风扇关闭指令失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Sent fan-off to " MACSTR, MAC2STR(s_bridge_mac));
    snprintf(reply, reply_size, "已发送指令：风扇已关闭。");
    return ESP_OK;
}
