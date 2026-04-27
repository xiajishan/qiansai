#pragma once

#include "esp_err.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"

#ifdef __cplusplus
extern "C" {
#endif

// MQ-2 配置
#define MQ2_GPIO_PIN            GPIO_NUM_6
#define MQ2_ADC_CHANNEL         ADC_CHANNEL_5   // GPIO6 对应 ADC1_CHANNEL_5
#define MQ2_ADC_UNIT            ADC_UNIT_1

// 校准参数（固定值）
// R0: 传感器在清洁空气中的阻值(KΩ)，由 RS_clean / 9.8 得出，需根据实际传感器预热后校准
#define MQ2_R0                  1.287f          // 清洁空气 RS≈12.61KΩ, R0 = 12.61/9.8 ≈ 1.287KΩ
#define MQ2_RL                  1.0f            // 负载电阻 1KΩ (单位: KΩ)

// 采样次数
#define MQ2_READ_TIMES          10

// MQ-2 数据结构
typedef struct {
    int raw_value;              // ADC 原始值 (0-4095)
    float voltage;              // 电压值 (V)
    float rs;                   // 传感器电阻 (KΩ)
    float ppm;                  // 烟雾浓度 PPM
    bool valid;                 // 数据是否有效
} mq2_data_t;

// 初始化 MQ-2
esp_err_t mq2_init(void);

// 反初始化 MQ-2
void mq2_deinit(void);

// 读取 MQ-2 原始 ADC 值
esp_err_t mq2_read_raw(int *raw_value);

// 读取 MQ-2 数据（包含 PPM 计算）
esp_err_t mq2_read(mq2_data_t *data);

// 计算 PPM 值
float mq2_calculate_ppm(int raw_value);

#ifdef __cplusplus
}
#endif
