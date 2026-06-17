#pragma once

#include "esp_err.h"
#include "driver/gpio.h"
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SD卡 SPI 引脚定义 */
#define SD_CS_GPIO      GPIO_NUM_2
#define SD_MOSI_GPIO    GPIO_NUM_11
#define SD_CLK_GPIO     GPIO_NUM_12
#define SD_MISO_GPIO    GPIO_NUM_13

#define SD_MOUNT_POINT  "/sdcard"

esp_err_t sdcard_init(void);
void sdcard_deinit(void);
bool sdcard_is_mounted(void);
esp_err_t sdcard_get_usage(size_t *out_total_kb, size_t *out_free_kb);
esp_err_t sdcard_list_files(const char *path);

#ifdef __cplusplus
}
#endif
