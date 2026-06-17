#include "audio_player.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "audio";

#define AUDIO_BUFFER_SIZE   4096

static i2s_chan_handle_t s_tx_handle = NULL;
static volatile bool s_playing = false;
static volatile bool s_stop_req = false;
static TaskHandle_t s_play_task = NULL;
static float s_vol_gain = 1.0f;   /* 音量增益倍率: 1.0=正常, 2.0=最大 */

/* 对16-bit PCM采样缓冲区应用增益（带限幅保护）*/
static void apply_gain(int16_t *samples, size_t byte_len)
{
    size_t count = byte_len / 2;
    for (size_t i = 0; i < count; i++) {
        int32_t s = (int32_t)samples[i] * s_vol_gain;
        if (s > 32767)  s = 32767;
        if (s < -32768) s = -32768;
        samples[i] = (int16_t)s;
    }
}

/* 解析WAV文件：读取头部获取格式信息 + 定位data chunk起始位置 */
static esp_err_t wav_parse(FILE *f, uint32_t *out_sample_rate,
                            uint8_t *out_channels, long *out_data_offset,
                            uint32_t *out_data_size)
{
    /* 读取前44字节 RIFF+fmt 头部 */
    uint8_t hdr[44];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr)) {
        ESP_LOGE(TAG, "Failed to read WAV header");
        return ESP_FAIL;
    }

    /* 验证 RIFF...WAVE */
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        ESP_LOGE(TAG, "Not a valid WAV file");
        return ESP_ERR_NOT_SUPPORTED;
    }

    /* 解析 fmt chunk — 结构从hdr偏移12开始对齐 */
    uint32_t fmt_size   = *(uint32_t *)(hdr + 16);
    uint16_t audio_fmt  = *(uint16_t *)(hdr + 20);
    uint16_t channels   = *(uint16_t *)(hdr + 22);
    uint32_t sample_rate = *(uint32_t *)(hdr + 24);
    uint16_t bits       = *(uint16_t *)(hdr + 34);

    ESP_LOGI(TAG, "WAV: fmt_size=%lu, fmt=%u, ch=%u, sr=%lu, bits=%u",
             fmt_size, audio_fmt, channels, sample_rate, bits);

    if (audio_fmt != 1) {
        ESP_LOGE(TAG, "Not PCM (format=%u)", audio_fmt);
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (bits != 16) {
        ESP_LOGE(TAG, "Only 16-bit supported (got %u-bit)", bits);
        return ESP_ERR_NOT_SUPPORTED;
    }

    *out_sample_rate = sample_rate;
    *out_channels    = channels;

    /* 跳过fmt chunk剩余部分（fmt_size可能>16），定位到下一个chunk */
    long next_chunk = 20 + fmt_size;
    fseek(f, next_chunk, SEEK_SET);

    /* 遍历chunk直到找到 "data" */
    while (1) {
        char chunk_id[4];
        uint32_t chunk_size;
        if (fread(chunk_id, 1, 4, f) != 4) return ESP_FAIL;
        if (fread(&chunk_size, 4, 1, f) != 1) return ESP_FAIL;

        if (memcmp(chunk_id, "data", 4) == 0) {
            *out_data_offset = ftell(f);
            *out_data_size   = chunk_size;
            ESP_LOGI(TAG, "WAV data: offset=%ld, size=%lu", *out_data_offset, *out_data_size);
            return ESP_OK;
        }
        fseek(f, chunk_size, SEEK_CUR);
    }
}

static void playback_task(void *arg)
{
    while (1) {
        uint32_t notify_val;
        if (xTaskNotifyWait(0, 0xFFFFFFFF, &notify_val, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        const char *path = (const char *)notify_val;
        if (!path) continue;

        s_playing = true;
        s_stop_req = false;

        FILE *f = fopen(path, "r");
        if (!f) {
            ESP_LOGE(TAG, "Cannot open: %s", path);
            s_playing = false;
            continue;
        }

        /* 解析WAV头部 */
        uint32_t sample_rate, data_size;
        uint8_t num_channels;
        long data_offset;
        if (wav_parse(f, &sample_rate, &num_channels, &data_offset, &data_size) != ESP_OK) {
            ESP_LOGE(TAG, "WAV parse failed");
            fclose(f);
            s_playing = false;
            continue;
        }

        fseek(f, data_offset, SEEK_SET);

        /* 配置I2S */
        if (s_tx_handle) {
            i2s_channel_disable(s_tx_handle);
            i2s_del_channel(s_tx_handle);
            s_tx_handle = NULL;
        }

        i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
        esp_err_t ret = i2s_new_channel(&chan_cfg, &s_tx_handle, NULL);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2S new channel failed");
            fclose(f);
            s_playing = false;
            continue;
        }

        i2s_std_config_t std_cfg = {
            .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
            .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                         num_channels == 2 ? I2S_SLOT_MODE_STEREO : I2S_SLOT_MODE_MONO),
            .gpio_cfg = {
                .mclk = I2S_GPIO_UNUSED,
                .bclk = I2S_BCLK_GPIO,
                .ws   = I2S_LRC_GPIO,
                .dout = I2S_DIN_GPIO,
                .din  = I2S_GPIO_UNUSED,
            },
        };
        ret = i2s_channel_init_std_mode(s_tx_handle, &std_cfg);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "I2S init std mode failed");
            i2s_del_channel(s_tx_handle);
            s_tx_handle = NULL;
            fclose(f);
            s_playing = false;
            continue;
        }

        i2s_channel_enable(s_tx_handle);
        ESP_LOGI(TAG, "Playing: %s (%lu Hz, %u ch)", path, sample_rate, num_channels);

        /* 双缓冲播放 */
        uint8_t *buf[2];
        buf[0] = malloc(AUDIO_BUFFER_SIZE);
        buf[1] = malloc(AUDIO_BUFFER_SIZE);

        if (buf[0] && buf[1]) {
            size_t n = fread(buf[0], 1, AUDIO_BUFFER_SIZE, f);
            int idx = 0;

            while (n > 0 && !s_stop_req) {
                if (s_vol_gain != 1.0f) {
                    apply_gain((int16_t *)buf[idx], n);
                }
                size_t written;
                i2s_channel_write(s_tx_handle, buf[idx], n, &written, portMAX_DELAY);
                idx ^= 1;
                n = fread(buf[idx], 1, AUDIO_BUFFER_SIZE, f);
            }
        } else {
            ESP_LOGE(TAG, "Failed to alloc playback buffers");
        }

        free(buf[0]);
        free(buf[1]);

        if (s_stop_req) {
            ESP_LOGI(TAG, "Playback stopped");
        } else {
            ESP_LOGI(TAG, "Playback complete");
        }

        vTaskDelay(pdMS_TO_TICKS(100));

        i2s_channel_disable(s_tx_handle);
        i2s_del_channel(s_tx_handle);
        s_tx_handle = NULL;
        fclose(f);
        s_playing = false;
    }

    s_play_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t audio_player_init(void)
{
    gpio_config_t sd_conf = {
        .pin_bit_mask = (1ULL << I2S_SD_GPIO),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&sd_conf);
    gpio_set_level(I2S_SD_GPIO, 1); /* HIGH = 功放工作 */

    xTaskCreate(playback_task, "audio_play", 4096, NULL, 3, &s_play_task);

    audio_player_set_volume(200); /* 最大音量 */

    ESP_LOGI(TAG, "MAX98357A ready (BCLK=7 LRC=8 DIN=9 SD=14)");
    return ESP_OK;
}

void audio_player_deinit(void)
{
    audio_player_stop();
    gpio_set_level(I2S_SD_GPIO, 0); /* 功放关断 */
}

esp_err_t audio_player_play_file(const char *path)
{
    if (!s_play_task) return ESP_ERR_INVALID_STATE;

    if (s_playing) {
        /* 先停掉当前播放 */
        audio_player_stop();
        /* 等待播放任务恢复 */
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    xTaskNotify(s_play_task, (uint32_t)path, eSetValueWithOverwrite);
    return ESP_OK;
}

void audio_player_stop(void)
{
    if (s_playing) {
        s_stop_req = true;
    }
}

bool audio_player_is_playing(void)
{
    return s_playing;
}

void audio_player_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 300) percent = 300;
    s_vol_gain = percent / 100.0f;
    ESP_LOGI(TAG, "Volume set to %d%% (gain=%.2f)", percent, s_vol_gain);
}
