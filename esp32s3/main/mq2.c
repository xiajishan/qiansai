#include "mq2.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

static const char *TAG = "mq2";

static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_adc_cali_handle = NULL;
static bool s_initialized = false;

esp_err_t mq2_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "MQ-2 already initialized");
        return ESP_OK;
    }

    // 配置 ADC 单元
    adc_oneshot_unit_init_cfg_t init_cfg = {
        .unit_id = MQ2_ADC_UNIT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };

    esp_err_t ret = adc_oneshot_new_unit(&init_cfg, &s_adc_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create ADC unit: %s", esp_err_to_name(ret));
        return ret;
    }

    // 配置 ADC 通道
    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN_DB_12,       // 12dB 衰减，量程 0-3.3V
        .bitwidth = ADC_BITWIDTH_12,    // 12 位分辨率
    };

    ret = adc_oneshot_config_channel(s_adc_handle, MQ2_ADC_CHANNEL, &chan_cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to config ADC channel: %s", esp_err_to_name(ret));
        adc_oneshot_del_unit(s_adc_handle);
        s_adc_handle = NULL;
        return ret;
    }

    // 创建 ADC 校准句柄（使用 curve fitting 方案）
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = MQ2_ADC_UNIT,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };

    ret = adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_adc_cali_handle);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to create ADC calibration scheme: %s", esp_err_to_name(ret));
        // 校准失败也可以继续使用，只是精度稍差
        s_adc_cali_handle = NULL;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "MQ-2 initialized on GPIO %d (ADC%d Channel %d)",
             MQ2_GPIO_PIN, MQ2_ADC_UNIT + 1, MQ2_ADC_CHANNEL);
    return ESP_OK;
}

void mq2_deinit(void)
{
    if (!s_initialized) {
        return;
    }

    if (s_adc_cali_handle != NULL) {
        adc_cali_delete_scheme_curve_fitting(s_adc_cali_handle);
        s_adc_cali_handle = NULL;
    }

    if (s_adc_handle != NULL) {
        adc_oneshot_del_unit(s_adc_handle);
        s_adc_handle = NULL;
    }

    s_initialized = false;
    ESP_LOGI(TAG, "MQ-2 deinitialized");
}

esp_err_t mq2_read_raw(int *raw_value)
{
    if (!s_initialized || s_adc_handle == NULL) {
        ESP_LOGE(TAG, "MQ-2 not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    if (raw_value == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // 多次采样取平均
    int32_t sum = 0;
    for (int i = 0; i < MQ2_READ_TIMES; i++) {
        int raw = 0;
        esp_err_t ret = adc_oneshot_read(s_adc_handle, MQ2_ADC_CHANNEL, &raw);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "ADC read failed: %s", esp_err_to_name(ret));
            return ret;
        }
        sum += raw;
        vTaskDelay(pdMS_TO_TICKS(5));
    }

    *raw_value = sum / MQ2_READ_TIMES;
    return ESP_OK;
}

float mq2_calculate_ppm(int raw_value)
{
    // ADC 分辨率 12 位 = 4096
    const int adc_resolution = 4096;
    const float vcc_sensor = 5.0f;  // MQ-2 传感器供电电压 5V
    const float vcc_adc = 3.3f;     // ESP32 ADC 参考电压 3.3V

    // 计算 ADC 输入电压值（0-3.3V 范围）
    float voltage_adc = (float)raw_value * vcc_adc / adc_resolution;

    // 无分压电路，ADC 直接接传感器输出脚
    float voltage_sensor = voltage_adc;

    // 计算 RS 值（传感器电阻）
    float rs = (vcc_sensor - voltage_sensor) / (voltage_sensor * MQ2_RL);

    float ratio = rs / MQ2_R0;
    float ppm = 613.9f * powf(ratio, -2.514f);

    // 确保 PPM 不为负数
    if (ppm < 0) {
        ppm = 0;
    }

    return ppm;
}

esp_err_t mq2_read(mq2_data_t *data)
{
    if (data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // 清零数据
    memset(data, 0, sizeof(mq2_data_t));

    // 读取原始 ADC 值
    int raw_value = 0;
    esp_err_t ret = mq2_read_raw(&raw_value);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read raw value");
        data->valid = false;
        return ret;
    }

    data->raw_value = raw_value;

    const float vcc_adc = 3.3f;
    const float vcc_sensor = 5.0f;
    const int adc_resolution = 4096;

    data->voltage = (float)raw_value * vcc_adc / adc_resolution;
    data->rs = (vcc_sensor - data->voltage) / (data->voltage * MQ2_RL);

    // 计算 PPM
    data->ppm = mq2_calculate_ppm(raw_value);

    data->valid = true;

    ESP_LOGD(TAG, "Raw: %d, Voltage: %.2fV, RS: %.2fKΩ, PPM: %.2f",
             data->raw_value, data->voltage, data->rs, data->ppm);

    return ESP_OK;
}
