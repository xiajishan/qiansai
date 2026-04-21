#include "pca9685.h"
#include "i2c_bus.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define PCA9685_REG_MODE1     0x00
#define PCA9685_REG_MODE2     0x01
#define PCA9685_REG_PRESCALE  0xFE
#define PCA9685_REG_LED0_ON_L 0x06

#define MODE1_RESTART         0x80
#define MODE1_SLEEP           0x10
#define MODE1_AI              0x20
#define MODE1_ALLCALL         0x01

#define MODE2_OUTDRV          0x04

static const char *TAG = "pca9685";

static uint8_t calc_prescale(uint16_t freq_hz)
{
    float prescaleval = 25000000.0f;
    prescaleval /= 4096.0f;
    prescaleval /= (float)freq_hz;
    prescaleval -= 1.0f;
    return (uint8_t)(prescaleval + 0.5f);
}

esp_err_t pca9685_read_mode1(i2c_bus_port_t port, uint8_t addr, uint8_t *mode1)
{
    return i2c_bus_read_reg(port, addr, PCA9685_REG_MODE1, mode1);
}

esp_err_t pca9685_init(i2c_bus_port_t port, uint8_t addr, uint16_t pwm_hz)
{
    if (pwm_hz == 0) return ESP_ERR_INVALID_ARG;

    esp_err_t ret;
    uint8_t oldmode = 0;

    ret = pca9685_read_mode1(port, addr, &oldmode);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Read MODE1 failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = i2c_bus_write_reg(port, addr, PCA9685_REG_MODE2, MODE2_OUTDRV);
    if (ret != ESP_OK) return ret;

    uint8_t prescale = calc_prescale(pwm_hz);

    uint8_t sleep_mode = (oldmode & ~MODE1_RESTART) | MODE1_SLEEP;
    ret = i2c_bus_write_reg(port, addr, PCA9685_REG_MODE1, sleep_mode);
    if (ret != ESP_OK) return ret;

    ret = i2c_bus_write_reg(port, addr, PCA9685_REG_PRESCALE, prescale);
    if (ret != ESP_OK) return ret;

    uint8_t wake_mode = (oldmode | MODE1_AI | MODE1_ALLCALL) & ~MODE1_SLEEP;
    ret = i2c_bus_write_reg(port, addr, PCA9685_REG_MODE1, wake_mode);
    if (ret != ESP_OK) return ret;

    vTaskDelay(pdMS_TO_TICKS(10));

    ret = i2c_bus_write_reg(port, addr, PCA9685_REG_MODE1, wake_mode | MODE1_RESTART);
    if (ret != ESP_OK) return ret;

    ESP_LOGI(TAG, "PCA9685 init OK: addr=0x%02X, freq=%uHz, prescale=%u",
             addr, pwm_hz, prescale);
    return ESP_OK;
}

esp_err_t pca9685_set_pwm(i2c_bus_port_t port, uint8_t addr, uint8_t channel, uint16_t on, uint16_t off)
{
    if (channel > 15) return ESP_ERR_INVALID_ARG;

    uint8_t reg = PCA9685_REG_LED0_ON_L + 4 * channel;
    uint8_t payload[5] = {
        reg,
        (uint8_t)(on & 0xFF),
        (uint8_t)((on >> 8) & 0x0F),
        (uint8_t)(off & 0xFF),
        (uint8_t)((off >> 8) & 0x0F),
    };

    i2c_buf_t tx = {.len = sizeof(payload), .buf = payload};
    return i2c_bus_transfer(port, addr, 1, &tx, I2C_FLAG_WRITE | I2C_FLAG_STOP);
}

esp_err_t pca9685_set_servo_tick(i2c_bus_port_t port, uint8_t addr, uint8_t channel, uint16_t tick)
{
    if (tick > 4095) return ESP_ERR_INVALID_ARG;
    return pca9685_set_pwm(port, addr, channel, 0, tick);
}
