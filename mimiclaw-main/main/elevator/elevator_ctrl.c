#include "elevator/elevator_ctrl.h"

#include "esp_now.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "elevator";

static const uint8_t s_esp32s3_mac[6] = ESP32S3_BRIDGE_MAC;

static esp_err_t ensure_peer_registered(void)
{
    if (esp_now_is_peer_exist(s_esp32s3_mac)) return ESP_OK;

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, s_esp32s3_mac, 6);
    peer.channel = 0;
    peer.ifidx   = WIFI_IF_STA;
    peer.encrypt = false;

    esp_err_t ret = esp_now_add_peer(&peer);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "add esp32s3 peer failed: %s", esp_err_to_name(ret));
    }
    return ret;
}

esp_err_t elevator_ctrl_init(void)
{
    ESP_LOGI(TAG, "Elevator ctrl init OK (ESP-NOW mode), peer=" MACSTR, MAC2STR(s_esp32s3_mac));
    return ESP_OK;
}

esp_err_t elevator_go_to_floor(uint8_t floor, char *reply, size_t reply_size)
{
    if (floor == 0) {
        snprintf(reply, reply_size, "楼层号不能为0，请输入1-255之间的楼层号。");
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = ensure_peer_registered();
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "ESP-NOW peer注册失败: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Send floor command via ESP-NOW: "F:3" for floor 3 */
    char cmd[16];
    snprintf(cmd, sizeof(cmd), "F:%u", floor);
    
    ret = esp_now_send(s_esp32s3_mac, (uint8_t *)cmd, strlen(cmd));
    if (ret != ESP_OK) {
        snprintf(reply, reply_size, "发送楼层指令失败: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Sent elevator command: %s to " MACSTR, cmd, MAC2STR(s_esp32s3_mac));
    snprintf(reply, reply_size, "已发送指令：电梯将前往%d楼。", floor);
    return ESP_OK;
}
