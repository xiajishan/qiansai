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
extern const uint8_t MIMICLAW_MAC[6];

#define TAG "espnow_sender"

/* ---- password system ---- */
#define DEFAULT_PASSWORD "888"

bool g_password_unlocked = false;              /* true after correct password */
static char s_password[PASSWORD_MAX_LEN + 1] = DEFAULT_PASSWORD;
static int  s_password_len = 3;                /* strlen("888") */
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
    char buf[64] = {0};
    int copy_len = len < (int)(sizeof(buf) - 1) ? len : (int)(sizeof(buf) - 1);
    memcpy(buf, data, copy_len);
    ESP_LOGI(TAG, "ESP-NOW recv %d bytes from " MACSTR ": '%s'", len, MAC2STR(info->src_addr), buf);

    /* ---- password verification (when locked) ---- */
    if (!g_password_unlocked) {
        if (len == s_password_len && memcmp(data, s_password, len) == 0) {
            g_password_unlocked = true;
            gpio_set_level(PASSWORD_UNLOCK_PIN, 1);
            ESP_LOGI(TAG, "[PASSWORD] correct, elevator unlocked");
            espnow_sender_send((uint8_t *)MIMICLAW_MAC, (uint8_t *)"y", 1);
            return;
        }
        /* When locked, only allow fan commands; elevator commands are blocked */
        if ((len == 5 && memcmp(data, "FunON", 5) == 0) ||
            (len == 6 && memcmp(data, "fan-on", 6) == 0)) {
            gpio_set_level(g_fan_gpio_pin, 1);
            ESP_LOGI(TAG, "[ESPNOW] fan ON (GPIO %d)", g_fan_gpio_pin);
            return;
        }
        if ((len == 6 && memcmp(data, "FunOff", 6) == 0) ||
            (len == 7 && memcmp(data, "fan-off", 7) == 0)) {
            gpio_set_level(g_fan_gpio_pin, 0);
            ESP_LOGI(TAG, "[ESPNOW] fan OFF (GPIO %d)", g_fan_gpio_pin);
            return;
        }
        /* Message length matches password length but content wrong → wrong attempt */
        if (len == s_password_len) {
            ESP_LOGW(TAG, "[PASSWORD] wrong password");
            espnow_sender_send((uint8_t *)MIMICLAW_MAC, (uint8_t *)"n", 1);
            return;
        }
        ESP_LOGW(TAG, "[PASSWORD] elevator locked, command ignored");
        return;
    }

    /* ---- password change (when unlocked): format "x<new_password>" ---- */
    if (len >= 2 && data[0] == 'x') {
        int new_len = len - 1;
        if (new_len > PASSWORD_MAX_LEN) {
            ESP_LOGW(TAG, "[PASSWORD] new password too long (max %d)", PASSWORD_MAX_LEN);
            return;
        }
        memcpy(s_password, &data[1], new_len);
        s_password[new_len] = '\0';
        s_password_len = new_len;
        ESP_LOGI(TAG, "[PASSWORD] changed to '%s'", s_password);
        return;
    }

    /* ---- fan commands (always allowed when unlocked) ---- */
    if ((len == 5 && memcmp(data, "FunON", 5) == 0) ||
        (len == 6 && memcmp(data, "fan-on", 6) == 0)) {
        gpio_set_level(g_fan_gpio_pin, 1);
        ESP_LOGI(TAG, "[ESPNOW] fan ON (GPIO %d)", g_fan_gpio_pin);
        return;
    }
    if ((len == 6 && memcmp(data, "FunOff", 6) == 0) ||
        (len == 7 && memcmp(data, "fan-off", 7) == 0)) {
        gpio_set_level(g_fan_gpio_pin, 0);
        ESP_LOGI(TAG, "[ESPNOW] fan OFF (GPIO %d)", g_fan_gpio_pin);
        return;
    }

    /* ---- elevator floor command: "F:<floor>" ---- */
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
    /* password status LED: LOW = locked, HIGH = unlocked */
    gpio_config_t led_cfg = {
        .pin_bit_mask = (1ULL << PASSWORD_UNLOCK_PIN),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_cfg));
    gpio_set_level(PASSWORD_UNLOCK_PIN, 0);   /* start locked */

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

bool espnow_check_password(const char *password)
{
    int pw_len = strlen(password);
    if (pw_len != s_password_len) return false;
    return (memcmp(password, s_password, s_password_len) == 0);
}

void espnow_uart_unlock(void)
{
    g_password_unlocked = true;
    gpio_set_level(PASSWORD_UNLOCK_PIN, 1);
    ESP_LOGI(TAG, "[PASSWORD] unlocked via UART");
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
