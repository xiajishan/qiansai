#include "onenet_mqtt.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "mqtt_client.h"
#include "cJSON.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

static const char *TAG = "onenet_mqtt";

static esp_mqtt_client_handle_t s_client = NULL;
static volatile bool s_connected = false;

// 当前传感器数据（实时值）
static sensor_data_t s_current_data = {
    .fan = 0,
    .humidity = 0,
    .smoke = 0,
    .temperature = 0
};

// 函数前向声明
static void onenet_report_task(void *arg);
static esp_err_t onenet_mqtt_start_report_task(void);
static void start_report_task_after_connect(void *arg);

// 构建 OneJSON 格式的属性上报数据
static char *build_property_json(const sensor_data_t *data)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }

    // id: 消息ID，使用时间戳
    char id_str[32];
    snprintf(id_str, sizeof(id_str), "%llu", (unsigned long long)esp_timer_get_time() / 1000);
    cJSON_AddStringToObject(root, "id", id_str);

    // version: 协议版本
    cJSON_AddStringToObject(root, "version", "1.0");

    // params: 属性参数
    cJSON *params = cJSON_AddObjectToObject(root, "params");

    // fan
    cJSON *fan_obj = cJSON_AddObjectToObject(params, "fan");
    cJSON_AddNumberToObject(fan_obj, "value", data->fan);

    // humidity
    cJSON *humidity_obj = cJSON_AddObjectToObject(params, "humidity");
    cJSON_AddNumberToObject(humidity_obj, "value", data->humidity);

    // smoke
    cJSON *smoke_obj = cJSON_AddObjectToObject(params, "smoke");
    cJSON_AddNumberToObject(smoke_obj, "value", data->smoke);

    // temperature
    cJSON *temp_obj = cJSON_AddObjectToObject(params, "temperature");
    cJSON_AddNumberToObject(temp_obj, "value", data->temperature);

    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    return json_str;
}

// MQTT 事件处理函数
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_CONNECTED - OneNet connected!");
        s_connected = true;

        // 订阅属性设置主题（用于接收云端下发的控制命令）
        int msg_id = esp_mqtt_client_subscribe(s_client, ONENET_TOPIC_PROPERTY_SET, 1);
        ESP_LOGI(TAG, "Subscribed to %s, msg_id=%d", ONENET_TOPIC_PROPERTY_SET, msg_id);

        // 订阅属性上报响应主题
        msg_id = esp_mqtt_client_subscribe(s_client, ONENET_TOPIC_PROPERTY_POST_REPLY, 1);
        ESP_LOGI(TAG, "Subscribed to %s, msg_id=%d", ONENET_TOPIC_PROPERTY_POST_REPLY, msg_id);
        break;

    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGI(TAG, "MQTT_EVENT_DISCONNECTED");
        s_connected = false;
        break;

    case MQTT_EVENT_SUBSCRIBED:
        ESP_LOGI(TAG, "MQTT_EVENT_SUBSCRIBED, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_UNSUBSCRIBED:
        ESP_LOGI(TAG, "MQTT_EVENT_UNSUBSCRIBED, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_PUBLISHED:
        ESP_LOGI(TAG, "MQTT_EVENT_PUBLISHED, msg_id=%d", event->msg_id);
        break;

    case MQTT_EVENT_DATA:
        ESP_LOGI(TAG, "MQTT_EVENT_DATA");
        ESP_LOGI(TAG, "Topic: %.*s", event->topic_len, event->topic);
        ESP_LOGI(TAG, "Data: %.*s", event->data_len, event->data);

        // 处理云端下发的属性设置命令
        if (strncmp(event->topic, ONENET_TOPIC_PROPERTY_SET, event->topic_len) == 0) {
            ESP_LOGI(TAG, "Received property set command from cloud");
            // TODO: 解析命令并执行相应操作
        }
        break;

    case MQTT_EVENT_ERROR:
        ESP_LOGI(TAG, "MQTT_EVENT_ERROR");
        if (event->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            ESP_LOGE(TAG, "Transport error: 0x%x", event->error_handle->esp_tls_last_esp_err);
        }
        break;

    default:
        ESP_LOGI(TAG, "Other event id:%d", event->event_id);
        break;
    }
}

esp_err_t onenet_mqtt_init(void)
{
    if (s_client != NULL) {
        ESP_LOGW(TAG, "MQTT client already initialized");
        return ESP_OK;
    }

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = ONENET_BROKER_URL,
        .credentials.client_id = ONENET_DEVICE_NAME,
        .credentials.username = ONENET_PRODUCT_ID,
        .credentials.authentication.password = ONENET_TOKEN,
    };

    ESP_LOGI(TAG, "Initializing OneNet MQTT...");
    ESP_LOGI(TAG, "Broker: %s", ONENET_BROKER_URL);
    ESP_LOGI(TAG, "Product ID: %s", ONENET_PRODUCT_ID);
    ESP_LOGI(TAG, "Device Name: %s", ONENET_DEVICE_NAME);

    s_client = esp_mqtt_client_init(&mqtt_cfg);
    if (s_client == NULL) {
        ESP_LOGE(TAG, "Failed to initialize MQTT client");
        return ESP_FAIL;
    }

    // 注册事件处理函数
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);

    // 启动数据上报任务监控
    xTaskCreate(start_report_task_after_connect, "onenet_connect_wait", 4096, NULL, 4, NULL);

    // 启动 MQTT 客户端
    esp_err_t ret = esp_mqtt_client_start(s_client);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start MQTT client: %s", esp_err_to_name(ret));
        esp_mqtt_client_destroy(s_client);
        s_client = NULL;
        return ret;
    }

    ESP_LOGI(TAG, "OneNet MQTT client started");
    return ESP_OK;
}

void onenet_mqtt_deinit(void)
{
    if (s_client == NULL) {
        return;
    }

    esp_mqtt_client_stop(s_client);
    esp_mqtt_client_destroy(s_client);
    s_client = NULL;
    s_connected = false;

    ESP_LOGI(TAG, "OneNet MQTT client deinitialized");
}

esp_err_t onenet_mqtt_report_data(const sensor_data_t *data)
{
    if (s_client == NULL) {
        ESP_LOGE(TAG, "MQTT client not initialized");
        return ESP_FAIL;
    }

    if (!s_connected) {
        ESP_LOGW(TAG, "MQTT not connected, cannot report data");
        return ESP_FAIL;
    }

    char *json_payload = build_property_json(data);
    if (json_payload == NULL) {
        ESP_LOGE(TAG, "Failed to build JSON payload");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Reporting data: %s", json_payload);

    int msg_id = esp_mqtt_client_publish(s_client, ONENET_TOPIC_PROPERTY_POST, json_payload, 0, 1, 0);
    free(json_payload);

    if (msg_id < 0) {
        ESP_LOGE(TAG, "Failed to publish data");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Data published, msg_id=%d", msg_id);
    return ESP_OK;
}

bool onenet_mqtt_is_connected(void)
{
    return s_connected;
}

void onenet_mqtt_get_test_data(sensor_data_t *data)
{
    if (data == NULL) {
        return;
    }

    // 测试数据，所有值都为 1
    data->fan = 1;
    data->humidity = 1;
    data->smoke = 1;
    data->temperature = 1;
}

void onenet_mqtt_update_temperature(float temperature)
{
    // 将浮点温度转换为整数（直接取整，不保留小数）
    s_current_data.temperature = (int)temperature;
    ESP_LOGD(TAG, "Temperature updated: %.1f -> %d", temperature, s_current_data.temperature);
}

void onenet_mqtt_update_humidity(float humidity)
{
    // 将浮点湿度转换为整数（直接取整，不保留小数）
    s_current_data.humidity = (int)humidity;
    ESP_LOGD(TAG, "Humidity updated: %.1f -> %d", humidity, s_current_data.humidity);
}

void onenet_mqtt_update_smoke(float ppm)
{
    // 将浮点 PPM 转换为整数（直接取整，不保留小数）
    s_current_data.smoke = (int)ppm;
    ESP_LOGD(TAG, "Smoke updated: %.2f -> %d", ppm, s_current_data.smoke);
}

void onenet_mqtt_get_sensor_data(sensor_data_t *data)
{
    if (data == NULL) {
        return;
    }

    // 复制当前传感器数据
    memcpy(data, &s_current_data, sizeof(sensor_data_t));
}

// 数据上报任务
static void onenet_report_task(void *arg)
{
    sensor_data_t data;

    ESP_LOGI(TAG, "Report task started, interval: %d ms", ONENET_REPORT_INTERVAL_MS);

    while (1) {
        // 获取当前传感器数据（包含DHT11实时数据）
        onenet_mqtt_get_sensor_data(&data);

        // 上报数据
        esp_err_t ret = onenet_mqtt_report_data(&data);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to report data");
        }

        // 等待下次上报
        vTaskDelay(pdMS_TO_TICKS(ONENET_REPORT_INTERVAL_MS));
    }
}

// 启动数据上报任务
static esp_err_t onenet_mqtt_start_report_task(void)
{
    BaseType_t ret = xTaskCreate(onenet_report_task, "onenet_report", 6144, NULL, 5, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create report task");
        return ESP_FAIL;
    }
    return ESP_OK;
}

// 在初始化完成后启动上报任务
static void start_report_task_after_connect(void *arg)
{
    (void)arg;
    // 等待 MQTT 连接建立
    int retry = 0;
    while (!onenet_mqtt_is_connected() && retry < 30) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        retry++;
    }

    if (onenet_mqtt_is_connected()) {
        ESP_LOGI(TAG, "MQTT connected, starting report task...");
        onenet_mqtt_start_report_task();
    } else {
        ESP_LOGE(TAG, "MQTT connection timeout, report task not started");
    }
    vTaskDelete(NULL);
}
