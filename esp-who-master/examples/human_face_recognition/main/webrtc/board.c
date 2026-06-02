#include "esp_log.h"
#include "codec_init.h"
#include "codec_board.h"
#include "sdkconfig.h"

static const char *TAG = "Board";

void init_board()
{
    ESP_LOGI(TAG, "Init audio codec (ES8311)");
    set_default_codec_board();
    codec_init_cfg_t cfg = {.reuse_dev = false};
    init_codec(&cfg);
}
