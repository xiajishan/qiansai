#pragma once

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    size_t len;
    uint8_t *buf;
} i2c_buf_t;

#define I2C_FLAG_READ   (0x01)
#define I2C_FLAG_STOP   (0x02)
#define I2C_FLAG_WRITE  (0x04)

typedef int i2c_bus_port_t;

#define I2C_BUS_PORT_MAX 2

esp_err_t i2c_bus_init(i2c_bus_port_t port, gpio_num_t sda, gpio_num_t scl, uint32_t freq_hz);
esp_err_t i2c_bus_transfer(i2c_bus_port_t port, uint16_t addr, size_t n, i2c_buf_t *bufs, unsigned int flags);

esp_err_t i2c_bus_write_reg(i2c_bus_port_t port, uint8_t dev_addr, uint8_t reg, uint8_t val);
esp_err_t i2c_bus_read_reg(i2c_bus_port_t port, uint8_t dev_addr, uint8_t reg, uint8_t *val);
esp_err_t i2c_bus_scan(i2c_bus_port_t port, uint8_t *found, size_t max_found, size_t *found_num);

#ifdef __cplusplus
}
#endif
