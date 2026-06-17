#pragma once
#include <functional>
#include <string>

namespace ui {

enum class DangerLevel { NORMAL = 0, WARNING = 1, DANGER = 2 };

class UARTLink {
public:
    static UARTLink &instance();

    void init();  // init UART1 (TX=GPIO20, RX=GPIO21, 115200 8N1), start RX task

    // Send command frames (P4 → S3)
    void sendCmdFloor(int floor);
    void sendCmdAlarm();
    void sendCmdLight(bool on);
    void sendCmdFan(bool on);
    void sendCmdDoor();
    void sendCmdPassword(const char *password);
    void sendFaceMatch();

    // Register callbacks for received DATA frames (S3 → P4)
    void setTempCallback(std::function<void(int)> cb)      { m_temp_cb = cb; }
    void setHumCallback(std::function<void(int)> cb)       { m_hum_cb = cb; }
    void setGasCallback(std::function<void(int)> cb)       { m_gas_cb = cb; }
    void setFloorCallback(std::function<void(int)> cb)     { m_floor_cb = cb; }
    void setDangerCallback(std::function<void(int)> cb)    { m_danger_cb = cb; }
    void setDangerHighCallback(std::function<void()> cb)  { m_danger_high_cb = cb; }

private:
    UARTLink() = default;
    static void rxTask(void *arg);
    void parseLine(const char *line);
    void sendFrame(const char *type, const char *key, int value, bool hasValue);

    std::function<void(int)> m_temp_cb;
    std::function<void(int)> m_hum_cb;
    std::function<void(int)> m_gas_cb;
    std::function<void(int)> m_floor_cb;
    std::function<void(int)> m_danger_cb;
    std::function<void()> m_danger_high_cb;
};

} // namespace ui
