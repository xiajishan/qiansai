#include "ui_uart.hpp"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include <cstring>
#include <cstdio>

static const char *TAG = "UARTLink";

#define UART_PORT       UART_NUM_2
#define UART_TX_PIN     4    // GPIO4  — clean, no conflict
#define UART_RX_PIN     5    // GPIO5  — clean, no conflict
#define UART_BAUD       115200
#define UART_BUF_SIZE   256

namespace ui {

UARTLink &UARTLink::instance() {
    static UARTLink inst;
    return inst;
}

void UARTLink::init() {
    uart_config_t cfg = {};
    cfg.baud_rate = UART_BAUD;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity    = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;

    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, UART_BUF_SIZE * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    // Pull-up RX pin to prevent floating → noise → framing errors → ISR storm
    gpio_set_pull_mode((gpio_num_t)UART_RX_PIN, GPIO_PULLUP_ONLY);
    ESP_LOGI(TAG, "GPIO%d pull-up enabled to suppress RX noise", UART_RX_PIN);

    xTaskCreate(rxTask, "uart_rx", 4096, this, 3, NULL);
    ESP_LOGI(TAG, "UART1 init OK: TX=GPIO%d RX=GPIO%d @ %d baud", UART_TX_PIN, UART_RX_PIN, UART_BAUD);
}

void UARTLink::sendFrame(const char *type, const char *key, int value, bool hasValue) {
    char buf[64];
    if (hasValue) {
        snprintf(buf, sizeof(buf), "%s:%s=%d\n", type, key, value);
    } else {
        snprintf(buf, sizeof(buf), "%s:%s\n", type, key);
    }
    int len = strlen(buf);
    int written = uart_write_bytes(UART_PORT, buf, len);
    ESP_LOGI(TAG, "TX [%d bytes]: %s", written, buf);
}

void UARTLink::sendCmdFloor(int floor)   { sendFrame("CMD", "FLOOR", floor, true); }
void UARTLink::sendCmdAlarm()            { sendFrame("CMD", "ALARM", 0, false); }
void UARTLink::sendCmdLight(bool on)     { sendFrame("CMD", "LIGHT", on ? 1 : 0, true); }
void UARTLink::sendCmdFan(bool on)       { sendFrame("CMD", "FAN", on ? 1 : 0, true); }
void UARTLink::sendCmdDoor()             { sendFrame("CMD", "DOOR", 1, true); }
void UARTLink::sendFaceMatch() {
    const char *frame = "FACE:MATCH\n";
    int len = strlen(frame);
    int written = uart_write_bytes(UART_PORT, frame, len);
    ESP_LOGI(TAG, "TX [%d bytes]: %s", written, frame);
}

void UARTLink::sendCmdPassword(const char *password) {
    char buf[64];
    snprintf(buf, sizeof(buf), "PW:%s\n", password);
    int len = strlen(buf);
    int written = uart_write_bytes(UART_PORT, buf, len);
    ESP_LOGI(TAG, "TX [%d bytes]: %s", written, buf);
}

void UARTLink::parseLine(const char *line) {
    // Format: TYPE:KEY=VALUE or TYPE:KEY
    if (line[0] == '\0') {
        ESP_LOGW(TAG, "RX parse: empty line, skipped");
        return;
    }

    ESP_LOGI(TAG, "RX line [%d chars]: '%s'", (int)strlen(line), line);

    char type[8] = {};
    char key[16] = {};
    int value = 0;
    bool hasValue = false;

    const char *colon = strchr(line, ':');
    if (!colon) {
        ESP_LOGW(TAG, "RX parse: no ':' separator in line '%s'", line);
        return;
    }
    size_t t_len = colon - line;
    if (t_len >= sizeof(type)) {
        ESP_LOGW(TAG, "RX parse: type too long (%d chars)", (int)t_len);
        return;
    }
    memcpy(type, line, t_len);

    const char *key_start = colon + 1;
    const char *eq = strchr(key_start, '=');
    if (eq) {
        size_t k_len = eq - key_start;
        if (k_len >= sizeof(key)) {
            ESP_LOGW(TAG, "RX parse: key too long (%d chars)", (int)k_len);
            return;
        }
        memcpy(key, key_start, k_len);
        value = atoi(eq + 1);
        hasValue = true;
    } else {
        strncpy(key, key_start, sizeof(key) - 1);
    }

    ESP_LOGI(TAG, "RX parsed: type='%s' key='%s' value=%d hasValue=%d", type, key, value, hasValue);

    if (strcmp(type, "DATA") != 0) {
        ESP_LOGI(TAG, "RX ignored: type='%s' (not DATA)", type);
        return;
    }

    if (strcmp(key, "TEMP") == 0) {
        if (m_temp_cb) { m_temp_cb(value); ESP_LOGI(TAG, "RX → callback: TEMP=%d", value); }
        else           { ESP_LOGW(TAG, "RX → TEMP=%d but no callback registered!", value); }
    } else if (strcmp(key, "HUM") == 0) {
        if (m_hum_cb)  { m_hum_cb(value);  ESP_LOGI(TAG, "RX → callback: HUM=%d", value); }
        else           { ESP_LOGW(TAG, "RX → HUM=%d but no callback registered!", value); }
    } else if (strcmp(key, "GAS") == 0) {
        if (m_gas_cb)  { m_gas_cb(value);  ESP_LOGI(TAG, "RX → callback: GAS=%d", value); }
        else           { ESP_LOGW(TAG, "RX → GAS=%d but no callback registered!", value); }
    } else if (strcmp(key, "FLOOR") == 0) {
        if (m_floor_cb) { m_floor_cb(value); ESP_LOGI(TAG, "RX → callback: FLOOR=%d", value); }
        else            { ESP_LOGW(TAG, "RX → FLOOR=%d but no callback registered!", value); }
    } else if (strcmp(key, "DANGER") == 0) {
        if (m_danger_cb) { m_danger_cb(value); ESP_LOGI(TAG, "RX → callback: DANGER=%d", value); }
        else             { ESP_LOGW(TAG, "RX → DANGER=%d but no callback registered!", value); }
    } else if (strcmp(key, "DANGER-HIGH") == 0 || strcmp(key, "danger-high") == 0) {
        if (m_danger_high_cb) { m_danger_high_cb(); ESP_LOGI(TAG, "RX → callback: DANGER-HIGH"); }
        else                  { ESP_LOGW(TAG, "RX → DANGER-HIGH but no callback registered!"); }
    } else {
        ESP_LOGW(TAG, "RX unknown key='%s', no handler", key);
    }
}

void UARTLink::rxTask(void *arg) {
    auto *self = (UARTLink *)arg;
    char buf[UART_BUF_SIZE];
    int pos = 0;
    uint32_t total_bytes = 0;
    uint32_t total_lines = 0;
    uint32_t total_overflows = 0;
    uint32_t total_timeout_flushes = 0;
    TickType_t last_stats_time = xTaskGetTickCount();
    TickType_t last_byte_time = 0;
    bool has_data = false;

    ESP_LOGI(TAG, "RX task started, waiting for data on GPIO%d...", UART_RX_PIN);

    while (true) {
        uint8_t byte;
        int len = uart_read_bytes(UART_PORT, &byte, 1, pdMS_TO_TICKS(100));
        TickType_t now = xTaskGetTickCount();

        // Periodic status report (every 10 seconds)
        if ((now - last_stats_time) >= pdMS_TO_TICKS(10000)) {
            ESP_LOGI(TAG, "RX stats: %lu bytes rx, %lu lines, %lu overflows, %lu timeout-flushes, buf pos=%d",
                     total_bytes, total_lines, total_overflows, total_timeout_flushes, pos);
            last_stats_time = now;
        }

        // Timeout flush: if data sits in buffer > 500ms without a newline, parse it
        if (has_data && pos > 0 && (now - last_byte_time) >= pdMS_TO_TICKS(500)) {
            buf[pos] = '\0';
            total_lines++;
            total_timeout_flushes++;
            ESP_LOGW(TAG, "RX timeout-flush [%d chars]: '%s' (sender missing \\n?)", pos, buf);
            self->parseLine(buf);
            pos = 0;
            has_data = false;
        }

        if (len <= 0) {
            vTaskDelay(1);  // yield to IDLE task, prevents WDT trigger
            continue;
        }

        total_bytes++;
        last_byte_time = now;
        has_data = true;

        if (byte == '\n') {
            if (pos > 0 && buf[pos-1] == '\r') pos--; // strip \r
            buf[pos] = '\0';
            if (pos > 0) {
                total_lines++;
            }
            self->parseLine(buf);
            pos = 0;
            has_data = false;
        } else if (pos < (int)sizeof(buf) - 1) {
            buf[pos++] = (char)byte;
        } else {
            // Buffer overflow: discard and reset
            total_overflows++;
            ESP_LOGW(TAG, "RX buffer overflow! Discarding %d bytes of partial data", pos);
            pos = 0;
            has_data = false;
        }
    }
}

} // namespace ui
