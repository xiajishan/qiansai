#pragma once

#include "i2c_bus.h"
#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PCA9685_DEFAULT_ADDR  0x40
#define PCA9685_DEFAULT_FREQ  50

#define SERVO_0_TICK    102
#define SERVO_45_TICK   187
#define SERVO_90_TICK   280
#define SERVO_135_TICK  373
#define SERVO_180_TICK  510

esp_err_t pca9685_init(i2c_bus_port_t port, uint8_t addr, uint16_t pwm_hz);
esp_err_t pca9685_set_pwm(i2c_bus_port_t port, uint8_t addr, uint8_t channel, uint16_t on, uint16_t off);
esp_err_t pca9685_set_servo_tick(i2c_bus_port_t port, uint8_t addr, uint8_t channel, uint16_t tick);
esp_err_t pca9685_read_mode1(i2c_bus_port_t port, uint8_t addr, uint8_t *mode1);

#ifdef __cplusplus
}
#endif
