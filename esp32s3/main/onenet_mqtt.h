#pragma once

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// OneNet MQTT 配置参数
#define ONENET_PRODUCT_ID       "563927Javo"
#define ONENET_DEVICE_NAME      "esp32s3"
#define ONENET_BROKER_URL       "mqtt://mqtts.heclouds.com:1883"

// Token (已生成，有效期到2099年)
#define ONENET_TOKEN            "version=2018-10-31&res=products%2F563927Javo%2Fdevices%2Fesp32s3&et=2092798631&method=md5&sign=MMkXQqoEvMkmwfWvKCb5qA%3D%3D"

// Topic 定义
#define ONENET_TOPIC_PROPERTY_POST      "$sys/563927Javo/esp32s3/thing/property/post"
#define ONENET_TOPIC_PROPERTY_POST_REPLY "$sys/563927Javo/esp32s3/thing/property/post/reply"
#define ONENET_TOPIC_PROPERTY_SET       "$sys/563927Javo/esp32s3/thing/property/set"
#define ONENET_TOPIC_PROPERTY_SET_REPLY "$sys/563927Javo/esp32s3/thing/property/set_reply"

// 数据上报间隔 (毫秒)
#define ONENET_REPORT_INTERVAL_MS       10000

// 传感器数据类型
typedef struct {
    int fan;            // 风扇状态 0/1
    int humidity;       // 湿度
    int smoke;          // 烟雾检测 0/1
    int temperature;    // 温度
} sensor_data_t;

// 初始化 OneNet MQTT 连接
esp_err_t onenet_mqtt_init(void);

// 断开 OneNet MQTT 连接
void onenet_mqtt_deinit(void);

// 上报传感器数据
esp_err_t onenet_mqtt_report_data(const sensor_data_t *data);

// 检查 MQTT 连接状态
bool onenet_mqtt_is_connected(void);

// 获取当前传感器数据（测试用，所有值为1）
void onenet_mqtt_get_test_data(sensor_data_t *data);

// 更新温湿度值（从DHT11读取）
void onenet_mqtt_update_temperature(float temperature);
void onenet_mqtt_update_humidity(float humidity);

// 更新烟雾值（从MQ-2读取）
void onenet_mqtt_update_smoke(float ppm);

// 获取当前传感器数据的实时值（包含DHT11数据）
void onenet_mqtt_get_sensor_data(sensor_data_t *data);

#ifdef __cplusplus
}
#endif
