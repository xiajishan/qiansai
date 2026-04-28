#ifndef UART_MONITOR_H
#define UART_MONITOR_H

#include <driver/uart.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <functional>

class UartMonitor {
private:
    uart_port_t uart_num_;
    TaskHandle_t task_handle_;
    bool alert_active_;
    std::function<void(bool)> buzzer_callback_;
    std::function<void(bool)> led_callback_;
    int current_floor_;
    bool initialized_;

    static void UartTask(void* param);
    void ProcessUartData();
    void TriggerAlert();
    void DismissAlert();
    void RegisterMcpTools();

public:
    explicit UartMonitor(uart_port_t uart_num);
    ~UartMonitor();

    void Start();
    void Stop();
    void SetBuzzerCallback(std::function<void(bool)> cb) { buzzer_callback_ = cb; }
    void SetLedCallback(std::function<void(bool)> cb) { led_callback_ = cb; }
    bool IsAlertActive() const { return alert_active_; }
    
    // 电梯控制功能
    bool SendElevatorToFloor(int floor);
    int GetCurrentFloor() const { return current_floor_; }
    bool IsValidFloor(int floor) const { return floor >= 1 && floor <= 4; }
    
    // 风扇控制功能
    bool SendFanCommand(const char* cmd);
    
    // 紧急求救功能
    bool SendEmergencySignal();
};

#endif // UART_MONITOR_H
