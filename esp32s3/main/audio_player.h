#pragma once

#include "esp_err.h"
#include "driver/gpio.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MAX98357A I2S 引脚定义（全部空闲，不冲突） */
#define I2S_BCLK_GPIO   GPIO_NUM_7
#define I2S_LRC_GPIO    GPIO_NUM_8
#define I2S_DIN_GPIO    GPIO_NUM_9
#define I2S_SD_GPIO     GPIO_NUM_14     /* shutdown: HIGH=工作, LOW=关断 */

esp_err_t audio_player_init(void);
void audio_player_deinit(void);
esp_err_t audio_player_play_file(const char *path);
void audio_player_stop(void);
bool audio_player_is_playing(void);
void audio_player_set_volume(int percent);   /* 100=正常, 200=最大 */

#ifdef __cplusplus
}
#endif
