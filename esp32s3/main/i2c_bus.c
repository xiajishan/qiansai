#include "i2c_bus.h"

#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include <stdbool.h>
#include <string.h>

static const char *TAG = "i2c_bus";

typedef struct {
    bool inited;
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t devs[128];
    uint32_t freq_hz;
} i2c_bus_ctx_t;

static i2c_bus_ctx_t s_buses[I2C_BUS_PORT_MAX] = {0};

static esp_err_t get_dev_handle(i2c_bus_port_t port, uint16_t addr, i2c_master_dev_handle_t *out)
{
    if (port < 0 || port >= I2C_BUS_PORT_MAX || out == NULL) return ESP_ERR_INVALID_ARG;
    if (addr >= 128) return ESP_ERR_INVALID_ARG;

    i2c_bus_ctx_t *ctx = &s_buses[port];
    if (!ctx->inited || ctx->bus == NULL) return ESP_ERR_INVALID_STATE;

    if (ctx->devs[addr] == NULL) {
        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addr,
            .scl_speed_hz = ctx->freq_hz,
        };
        esp_err_t ret = i2c_master_bus_add_device(ctx->bus, &dev_cfg, &ctx->devs[addr]);
        if (ret != ESP_OK) return ret;
    }

    *out = ctx->devs[addr];
    return ESP_OK;
}

esp_err_t i2c_bus_init(i2c_bus_port_t port, gpio_num_t sda, gpio_num_t scl, uint32_t freq_hz)
{
    if (port < 0 || port >= I2C_BUS_PORT_MAX) return ESP_ERR_INVALID_ARG;

    i2c_bus_ctx_t *ctx = &s_buses[port];

    if (ctx->inited && ctx->bus != NULL) {
        ESP_LOGI(TAG, "I2C already init: port=%d", port);
        return ESP_OK;
    }

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = port,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    esp_err_t ret = i2c_new_master_bus(&bus_cfg, &ctx->bus);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ctx->freq_hz = freq_hz;
    memset(ctx->devs, 0, sizeof(ctx->devs));
    ctx->inited = true;

    ESP_LOGI(TAG, "I2C init OK: port=%d SDA=%d SCL=%d freq=%lu",
             (int)port, (int)sda, (int)scl, (unsigned long)freq_hz);
    return ESP_OK;
}

esp_err_t i2c_bus_transfer(i2c_bus_port_t port, uint16_t addr, size_t n,
                           i2c_buf_t *bufs, unsigned int flags)
{
    if (n == 0 || bufs == NULL) return ESP_ERR_INVALID_ARG;

    i2c_master_dev_handle_t dev = NULL;
    esp_err_t ret = get_dev_handle(port, addr, &dev);
    if (ret != ESP_OK) return ret;

    if ((flags & I2C_FLAG_WRITE) && (flags & I2C_FLAG_READ)) {
        if (n < 2) return ESP_ERR_INVALID_ARG;
        return i2c_master_transmit_receive(dev,
                                           bufs[0].buf, bufs[0].len,
                                           bufs[1].buf, bufs[1].len,
                                           -1);
    }

    if (flags & I2C_FLAG_WRITE) {
        return i2c_master_transmit(dev, bufs[0].buf, bufs[0].len, -1);
    }

    if (flags & I2C_FLAG_READ) {
        return i2c_master_receive(dev, bufs[0].buf, bufs[0].len, -1);
    }

    return ESP_ERR_INVALID_ARG;
}

esp_err_t i2c_bus_write_reg(i2c_bus_port_t port, uint8_t dev_addr, uint8_t reg, uint8_t val)
{
    uint8_t payload[2] = {reg, val};
    i2c_buf_t tx = {.len = sizeof(payload), .buf = payload};
    return i2c_bus_transfer(port, dev_addr, 1, &tx, I2C_FLAG_WRITE | I2C_FLAG_STOP);
}

esp_err_t i2c_bus_read_reg(i2c_bus_port_t port, uint8_t dev_addr, uint8_t reg, uint8_t *val)
{
    uint8_t reg_addr = reg;
    i2c_buf_t bufs[2] = {
        {.len = 1, .buf = &reg_addr},
        {.len = 1, .buf = val},
    };
    return i2c_bus_transfer(port, dev_addr, 2, bufs,
                            I2C_FLAG_WRITE | I2C_FLAG_READ | I2C_FLAG_STOP);
}

esp_err_t i2c_bus_scan(i2c_bus_port_t port, uint8_t *found, size_t max_found, size_t *found_num)
{
    if (port < 0 || port >= I2C_BUS_PORT_MAX) return ESP_ERR_INVALID_ARG;
    if (found_num) *found_num = 0;

    i2c_bus_ctx_t *ctx = &s_buses[port];
    if (!ctx->inited || ctx->bus == NULL) return ESP_ERR_INVALID_STATE;

    size_t count = 0;
    for (uint8_t addr = 1; addr < 0x78; addr++) {
        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addr,
            .scl_speed_hz = ctx->freq_hz,
        };

        i2c_master_dev_handle_t probe = NULL;
        esp_err_t ret = i2c_master_bus_add_device(ctx->bus, &dev_cfg, &probe);
        if (ret != ESP_OK || probe == NULL) {
            continue;
        }

        uint8_t dummy = 0;
        ret = i2c_master_receive(probe, &dummy, 1, 20);
        i2c_master_bus_rm_device(probe);

        if (ret == ESP_OK || ret == ESP_ERR_INVALID_RESPONSE) {
            if (found && count < max_found) {
                found[count] = addr;
            }
            count++;
        }
    }

    if (found_num) *found_num = count;
    ESP_LOGI(TAG, "I2C scan done: %u device(s)", (unsigned)count);
    return ESP_OK;
}
