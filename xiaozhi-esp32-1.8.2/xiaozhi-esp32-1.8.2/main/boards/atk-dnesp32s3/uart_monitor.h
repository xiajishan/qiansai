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

    static void UartTask(void* param);
    void ProcessUartData();
    void TriggerAlert();
    void DismissAlert();

public:
    explicit UartMonitor(uart_port_t uart_num);
    ~UartMonitor();

    void Start();
    void Stop();
    void SetBuzzerCallback(std::function<void(bool)> cb) { buzzer_callback_ = cb; }
    bool IsAlertActive() const { return alert_active_; }
};

#endif // UART_MONITOR_H
