#include "webrtc.h"
#include "common.h"
#include "esp_webrtc.h"
#include "esp_webrtc_defaults.h"
#include "esp_peer_default.h"
#include "media_lib_os.h"
#include "esp_log.h"
#include "codec_init.h"
#include "codec_board.h"
#include "esp_codec_dev.h"
#include "av_render.h"
#include "av_render_default.h"
#include "esp_capture.h"
#include "esp_capture_defaults.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_enc_default.h"
#include "driver/gpio.h"
#include "ui/ui_uart.hpp"
#include <cstring>

#define TAG "WEBRTC"

#define SAME_STR(a, b) (strncmp(a, b, sizeof(b) - 1) == 0)
#define SEND_CMD(webrtc, cmd) \
    esp_webrtc_send_custom_data(webrtc, ESP_WEBRTC_CUSTOM_DATA_VIA_SIGNALING, (uint8_t *)cmd, strlen(cmd))

#define CMD_ACCEPT_CALL "ACCEPT_CALL"
#define CMD_DENY_CALL   "DENY_CALL"
#define CMD_OPEN_DOOR   "OPEN_DOOR"
#define CMD_DOOR_OPENED "DOOR_OPENED"
#define CMD_RING        "RING"

static esp_webrtc_handle_t s_webrtc = nullptr;
static esp_capture_handle_t  s_capture = nullptr;
static av_render_handle_t    s_player  = nullptr;

namespace webrtc {

// ---------------------------------------------------------------
static int on_custom_cmd(esp_webrtc_custom_data_via_t via, uint8_t *data, int size, void *ctx)
{
    if (size == 0 || !s_webrtc) return 0;
    const char *cmd = (const char *)data;
    ESP_LOGI(TAG, "Custom cmd: %.*s", size, cmd);

    if (SAME_STR(cmd, CMD_ACCEPT_CALL)) {
        esp_webrtc_enable_peer_connection(s_webrtc, true);
        ESP_LOGI(TAG, "Center accepted call");
    } else if (SAME_STR(cmd, CMD_DENY_CALL)) {
        esp_webrtc_enable_peer_connection(s_webrtc, false);
        ESP_LOGI(TAG, "Center denied call");
    } else if (SAME_STR(cmd, CMD_OPEN_DOOR)) {
        ESP_LOGI(TAG, "Center opened door -> sending UART CMD:DOOR=1");
        ui::UARTLink::instance().sendCmdDoor();
        SEND_CMD(s_webrtc, CMD_DOOR_OPENED);
    }
    return 0;
}

static int on_webrtc_event(esp_webrtc_event_t *event, void *ctx)
{
    if (event->type == ESP_WEBRTC_EVENT_CONNECTING) {
        ESP_LOGI(TAG, "WebRTC event: CONNECTING");
    } else if (event->type == ESP_WEBRTC_EVENT_CONNECTED) {
        ESP_LOGI(TAG, "WebRTC event: CONNECTED");
        WebRTCCall::instance().notifyState(CallState::CONNECTED);
    } else if (event->type == ESP_WEBRTC_EVENT_CONNECT_FAILED
               || event->type == ESP_WEBRTC_EVENT_DISCONNECTED) {
        ESP_LOGI(TAG, "WebRTC event: DISCONNECTED");
        WebRTCCall::instance().notifyState(CallState::DISCONNECTED);
    }
    return 0;
}

// ---------------------------------------------------------------
WebRTCCall &WebRTCCall::instance()
{
    static WebRTCCall inst;
    return inst;
}

void WebRTCCall::init()
{
    init_board();
    ESP_LOGI(TAG, "Codec init done, playback=%p record=%p",
             get_playback_handle(), get_record_handle());
}

bool WebRTCCall::buildMedia()
{
    if (m_media_built) return true;

    esp_audio_dec_register_default();
    esp_audio_enc_register_default();

    // --- Audio capture ---
    esp_capture_audio_dev_src_cfg_t codec_cfg = {
        .record_handle = get_record_handle(),
    };
    auto *aud_src = esp_capture_new_audio_dev_src(&codec_cfg);
    if (!aud_src) {
        ESP_LOGE(TAG, "Fail to create audio source");
        return false;
    }

    esp_capture_cfg_t cap_cfg = {
        .sync_mode = ESP_CAPTURE_SYNC_MODE_AUDIO,
        .audio_src = aud_src,
        .video_src = nullptr,
        .share_overlay = false,
    };
    esp_capture_open(&cap_cfg, &s_capture);

    // --- Audio render ---
    i2s_render_cfg_t i2s_cfg = {};
    i2s_cfg.fixed_clock = true;
    i2s_cfg.play_handle = get_playback_handle();
    auto *aud_render = av_render_alloc_i2s_render(&i2s_cfg);
    if (!aud_render) {
        ESP_LOGE(TAG, "Fail to create audio render");
        return false;
    }

    av_render_cfg_t render_cfg = {};
    render_cfg.audio_render = aud_render;
    render_cfg.video_render = nullptr;
    render_cfg.audio_raw_fifo_size = 4096;
    render_cfg.audio_render_fifo_size = 6 * 1024;
    render_cfg.allow_drop_data = false;
    s_player = av_render_open(&render_cfg);
    if (!s_player) {
        ESP_LOGE(TAG, "Fail to create player");
        return false;
    }

    // PA (GPIO 53) + unmute DAC + ADC — ES8311 enable() never called
    gpio_set_direction(GPIO_NUM_53, GPIO_MODE_OUTPUT);
    gpio_set_level(GPIO_NUM_53, 1);
    esp_codec_dev_set_out_mute(get_playback_handle(), false);
    esp_codec_dev_set_in_mute(get_record_handle(), false);

    esp_codec_dev_set_out_vol(get_playback_handle(), 100);
    ESP_LOGI(TAG, "PA ON, DAC/ADC unmuted, vol=100");

    m_media_built = true;
    ESP_LOGI(TAG, "Audio media pipeline built");
    return true;
}

bool WebRTCCall::joinRoom(const char *room_url, const char *room_id)
{
    if (!room_url || !room_url[0]) {
        ESP_LOGE(TAG, "Room URL not set");
        return false;
    }
    if (!buildMedia()) {
        ESP_LOGE(TAG, "Failed to build media");
        return false;
    }
    if (s_webrtc) {
        ESP_LOGI(TAG, "Already in room, leaving first...");
        esp_webrtc_close(s_webrtc);
        s_webrtc = nullptr;
    }

    snprintf(m_room_id, sizeof(m_room_id), "%s", room_id);

    esp_peer_default_cfg_t peer_cfg = {
        .agent_recv_timeout = 500,
    };
    esp_webrtc_cfg_t cfg = {
        .signaling_impl = esp_signaling_get_apprtc_impl(),
        .signaling_cfg = {
            .signal_url = (char *)room_url,
        },
        .peer_impl = esp_peer_get_default_impl(),
        .peer_cfg = {
            .audio_info = {
#ifdef WEBRTC_SUPPORT_OPUS
                .codec = ESP_PEER_AUDIO_CODEC_OPUS,
                .sample_rate = 16000,
                .channel = 2,
#else
                .codec = ESP_PEER_AUDIO_CODEC_G711A,
#endif
            },
            .audio_dir = ESP_PEER_MEDIA_DIR_SEND_RECV,
            .video_dir = ESP_PEER_MEDIA_DIR_NONE,
            .no_auto_reconnect = true,
            .extra_cfg = &peer_cfg,
            .extra_size = sizeof(peer_cfg),
            .on_custom_data = on_custom_cmd,
        },
    };

    int ret = esp_webrtc_open(&cfg, &s_webrtc);
    if (ret != 0) {
        ESP_LOGE(TAG, "Fail to open webrtc: %d", ret);
        return false;
    }

    esp_webrtc_media_provider_t media_provider = {
        .capture = s_capture,
        .player = s_player,
    };
    esp_webrtc_set_media_provider(s_webrtc, &media_provider);
    esp_webrtc_set_event_handler(s_webrtc, on_webrtc_event, nullptr);
    esp_webrtc_enable_peer_connection(s_webrtc, false);

    ret = esp_webrtc_start(s_webrtc);
    if (ret != 0) {
        ESP_LOGE(TAG, "Fail to start webrtc: %d", ret);
        esp_webrtc_close(s_webrtc);
        s_webrtc = nullptr;
        return false;
    }

    ESP_LOGI(TAG, "Joined room: %s", m_room_id);
    return true;
}

void WebRTCCall::sendRing()
{
    if (!s_webrtc) {
        ESP_LOGW(TAG, "Not in room, cannot send ring");
        return;
    }
    ESP_LOGI(TAG, "Sending RING to center");
    SEND_CMD(s_webrtc, CMD_RING);
}

void WebRTCCall::stop()
{
    if (s_webrtc) {
        esp_webrtc_handle_t handle = s_webrtc;
        s_webrtc = nullptr;
        ESP_LOGI(TAG, "Leaving room, stopping webrtc %p", handle);
        esp_webrtc_close(handle);
    }
    gpio_set_level(GPIO_NUM_53, 0);
    if (s_player) {
        av_render_close(s_player);
        s_player = nullptr;
    }
    if (s_capture) {
        esp_capture_close(s_capture);
        s_capture = nullptr;
    }
    m_media_built = false;
    ESP_LOGI(TAG, "WebRTC resources released");
}

void WebRTCCall::query()
{
    if (s_webrtc) esp_webrtc_query(s_webrtc);
}

void WebRTCCall::notifyState(CallState state)
{
    if (m_state_cb) m_state_cb(state);
}

} // namespace webrtc
