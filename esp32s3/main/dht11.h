#pragma once

#include "esp_err.h"
#include "driver/gpio.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// DHT11 数据引脚定义
#define DHT11_GPIO_PIN      GPIO_NUM_3

// DHT11 数据结构
typedef struct {
    uint8_t humidity_int;      // 湿度整数部分
    uint8_t humidity_dec;      // 湿度小数部分
    uint8_t temperature_int;   // 温度整数部分
    uint8_t temperature_dec;   // 温度小数部分
    uint8_t checksum;          // 校验和
    bool valid;                // 数据是否有效
} dht11_data_t;

// 初始化 DHT11
esp_err_t dht11_init(gpio_num_t gpio_pin);

// 读取 DHT11 数据
esp_err_t dht11_read(dht11_data_t *data);

// 获取温度值（带一位小数）
float dht11_get_temperature(const dht11_data_t *data);

// 获取湿度值（带一位小数）
float dht11_get_humidity(const dht11_data_t *data);

// 校验数据是否有效
bool dht11_check_checksum(const dht11_data_t *data);

#ifdef __cplusplus
}
#endif
