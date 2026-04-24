#include "espnow_sender.h"
#include "elevator_ctrl.h"

#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "driver/gpio.h"

/* External fan GPIO pin (defined in main.c) */
extern gpio_num_t g_fan_gpio_pin;

#define TAG "espnow_sender"
#define WIFI_SSID "jishan"
#define WIFI_PASS "1231231230"
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define MAX_RETRY 10

static EventGroupHandle_t s_wifi_event_group;
static int s_retry = 0;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry < MAX_RETRY) {
            esp_wifi_connect();
            s_retry++;
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "got ip:" IPSTR, IP2STR(&event->ip_info.ip));
        s_retry = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static void send_cb(const uint8_t *mac, esp_now_send_status_t status)
{
    ESP_LOGI(TAG, "send to " MACSTR " %s",
             MAC2STR(mac),
             status == ESP_NOW_SEND_SUCCESS ? "OK" : "FAIL");
}

static void recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    // 打印原始数据，方便调试
    char buf[64] = {0};
    int copy_len = len < (int)(sizeof(buf) - 1) ? len : (int)(sizeof(buf) - 1);
    memcpy(buf, data, copy_len);
    ESP_LOGI(TAG, "ESP-NOW recv %d bytes from " MACSTR ": '%s'", len, MAC2STR(info->src_addr), buf);

    /* Check for fan control commands first */
    if (len == 5 && memcmp(data, "FunON", 5) == 0) {
        gpio_set_level(g_fan_gpio_pin, 1);
        ESP_LOGI(TAG, "[ESPNOW] fan ON (GPIO %d)", g_fan_gpio_pin);
        return;
    }
    if (len == 6 && memcmp(data, "FunOff", 6) == 0) {
        gpio_set_level(g_fan_gpio_pin, 0);
        ESP_LOGI(TAG, "[ESPNOW] fan OFF (GPIO %d)", g_fan_gpio_pin);
        return;
    }

    // 格式: "F:<floor_num>", 例如 "F:3"
    if (len < 3) return;
    if (data[0] != 'F' || data[1] != ':') return;

    int floor = atoi((const char *)&data[2]);
    ESP_LOGI(TAG, "floor cmd: %d", floor);

    if (floor < 1 || floor > ELEVATOR_FLOORS) {
        ESP_LOGW(TAG, "floor %d out of range (1~%d)", floor, ELEVATOR_FLOORS);
        return;
    }
    elevator_cmd_send((elevator_cmd_t)floor);
}

esp_err_t espnow_sender_init(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t inst_any, inst_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, &inst_any));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler, NULL, &inst_got_ip));

    wifi_config_t wifi_cfg = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(15000));
    if (!(bits & WIFI_CONNECTED_BIT)) {
        ESP_LOGW(TAG, "WiFi connect failed, ESP-NOW may not work on correct channel");
    }

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(send_cb));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(recv_cb));

    ESP_LOGI(TAG, "ESP-NOW sender ready");
    return ESP_OK;
}

esp_err_t espnow_sender_send(const uint8_t *peer_mac, const uint8_t *data, size_t len)
{
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, peer_mac, 6);
    peer.channel = 0;
    peer.ifidx = ESP_IF_WIFI_STA;
    peer.encrypt = false;

    if (!esp_now_is_peer_exist(peer_mac)) {
        esp_err_t ret = esp_now_add_peer(&peer);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "add peer failed: %s", esp_err_to_name(ret));
            return ret;
        }
    }

    return esp_now_send(peer_mac, data, len);
}
