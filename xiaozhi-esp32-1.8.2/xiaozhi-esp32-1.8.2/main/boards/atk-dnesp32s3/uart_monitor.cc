#include "uart_monitor.h"
#include "application.h"
#include "config.h"
#include "assets/lang_config.h"
#include "board.h"
#include "display/display.h"
#include <esp_log.h>
#include <string.h>

#define TAG "UartMonitor"
#define BUF_SIZE 128

UartMonitor::UartMonitor(uart_port_t uart_num)
    : uart_num_(uart_num), task_handle_(nullptr), alert_active_(false), buzzer_callback_(nullptr) {
}

UartMonitor::~UartMonitor() {
    Stop();
}

void UartMonitor::Start() {
    ESP_LOGI(TAG, "正在初始化 UART...");
    
    // 配置 UART 参数
    uart_config_t uart_config = {
        .baud_rate = ALERT_UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    // 安装 UART 驱动
    int intr_alloc_flags = 0;
    esp_err_t ret;
    
    ret = uart_driver_install(uart_num_, BUF_SIZE * 2, 0, 0, NULL, intr_alloc_flags);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART 驱动安装失败: %s", esp_err_to_name(ret));
        return;
    }
    
    ret = uart_param_config(uart_num_, &uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART 参数配置失败: %s", esp_err_to_name(ret));
        return;
    }
    
    ret = uart_set_pin(uart_num_, ALERT_UART_TX_PIN, ALERT_UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "UART 引脚设置失败: %s", esp_err_to_name(ret));
        return;
    }

    ESP_LOGI(TAG, "UART 监控已启动！");
    ESP_LOGI(TAG, "GPIO配置: TX=%d, RX=%d", ALERT_UART_TX_PIN, ALERT_UART_RX_PIN);
    ESP_LOGI(TAG, "波特率: %d", ALERT_UART_BAUD_RATE);
    ESP_LOGI(TAG, "指令说明: 发送 '1' 触发警报，发送 '0' 解除警报");

    // 发送开机调试信息
    const char* init_msg = "ESP32 UART Ready\r\n";
    uart_write_bytes(uart_num_, init_msg, strlen(init_msg));
    ESP_LOGI(TAG, "已发送开机调试信息: %s", init_msg);

    // 创建接收任务
    BaseType_t task_ret = xTaskCreate(UartTask, "uart_monitor_task", 4096, this, 5, &task_handle_);
    if (task_ret != pdPASS) {
        ESP_LOGE(TAG, "UART 任务创建失败");
        return;
    }
    ESP_LOGI(TAG, "UART 监控任务创建成功");
}

void UartMonitor::Stop() {
    if (task_handle_ != nullptr) {
        vTaskDelete(task_handle_);
        task_handle_ = nullptr;
    }
    uart_driver_delete(uart_num_);
}

void UartMonitor::UartTask(void* param) {
    auto* monitor = static_cast<UartMonitor*>(param);
    monitor->ProcessUartData();
}

void UartMonitor::ProcessUartData() {
    uint8_t data[BUF_SIZE];
    ESP_LOGI(TAG, "UART 数据接收任务开始运行");

    while (true) {
        // 读取 UART 数据
        int len = uart_read_bytes(uart_num_, data, BUF_SIZE - 1, pdMS_TO_TICKS(100));
        
        if (len > 0) {
            data[len] = '\0';
            ESP_LOGI(TAG, "收到 UART 数据[%d字节]: %s", len, data);

            // 检查接收到的字符
            for (int i = 0; i < len; i++) {
                char ch = static_cast<char>(data[i]);
                ESP_LOGI(TAG, "处理字符[%d]: '%c' (0x%02X)", i, ch, (uint8_t)ch);
                
                if (ch == '1') {
                    ESP_LOGW(TAG, "收到触发信号 '1'，启动警报！");
                    // 发送确认回复
                    const char* ack = "ACK:1\r\n";
                    uart_write_bytes(uart_num_, ack, strlen(ack));
                    ESP_LOGI(TAG, "已发送确认: %s", ack);
                    TriggerAlert();
                } else if (ch == '0') {
                    ESP_LOGI(TAG, "收到解除信号 '0'，解除警报！");
                    // 发送确认回复
                    const char* ack = "ACK:0\r\n";
                    uart_write_bytes(uart_num_, ack, strlen(ack));
                    ESP_LOGI(TAG, "已发送确认: %s", ack);
                    DismissAlert();
                } else {
                    ESP_LOGW(TAG, "收到未知字符: '%c' (0x%02X)，忽略", ch, (uint8_t)ch);
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void UartMonitor::TriggerAlert() {
    if (alert_active_) {
        ESP_LOGI(TAG, "警报已经处于激活状态，忽略重复触发");
        // 即使已经激活，也发送确认
        const char* msg = "ALERT:ALREADY_ACTIVE\r\n";
        uart_write_bytes(uart_num_, msg, strlen(msg));
        return;
    }

    alert_active_ = true;
    ESP_LOGW(TAG, "========== 警报触发 ==========");
    ESP_LOGW(TAG, "状态: 有危险品进入电梯！");

    if (buzzer_callback_) {
        ESP_LOGI(TAG, "蜂鸣器响");
        buzzer_callback_(true);
    }

    // 使用 Schedule 在主线程中执行 UI 更新和音效播放
    Application::GetInstance().Schedule([this]() {
        ESP_LOGW(TAG, "在主线程中显示警报信息并播放音效");
        
        // 获取显示对象
        auto display = Board::GetInstance().GetDisplay();
        
        // 直接设置显示内容（不依赖 Alert 函数的状态检查）
        display->SetStatus(Lang::Strings::WARNING);           // 状态：警告
        display->SetEmotion("surprised");                      // 表情：惊讶
        display->SetChatMessage("system", "有危险品进入电梯！"); // 消息内容
        
        // 播放警报音效
        Application::GetInstance().PlaySound(Lang::Sounds::P3_EXCLAMATION);
        
        ESP_LOGW(TAG, "警报显示和音效已触发");
        
        // 发送警报已触发确认
        const char* msg = "ALERT:TRIGGERED\r\n";
        uart_write_bytes(uart_num_, msg, strlen(msg));
        ESP_LOGI(TAG, "已发送警报触发确认");
    });
}

void UartMonitor::DismissAlert() {
    if (!alert_active_) {
        ESP_LOGI(TAG, "警报未激活，无需解除");
        const char* msg = "ALERT:NOT_ACTIVE\r\n";
        uart_write_bytes(uart_num_, msg, strlen(msg));
        return;
    }

    alert_active_ = false;
    ESP_LOGI(TAG, "========== 警报解除 ==========");

    if (buzzer_callback_) {
        ESP_LOGI(TAG, "蜂鸣器停");
        buzzer_callback_(false);
    }

    // 使用 Schedule 在主线程中执行 UI 更新
    Application::GetInstance().Schedule([this]() {
        ESP_LOGI(TAG, "在主线程中解除警报显示");
        
        // 直接恢复显示（不依赖 DismissAlert 函数的状态检查）
        auto display = Board::GetInstance().GetDisplay();
        display->SetStatus(Lang::Strings::STANDBY);  // 恢复待命状态
        display->SetEmotion("neutral");               // 恢复中性表情
        display->SetChatMessage("system", "");       // 清空消息
        
        ESP_LOGI(TAG, "警报显示已解除");
        
        // 发送警报已解除确认
        const char* msg = "ALERT:DISMISSED\r\n";
        uart_write_bytes(uart_num_, msg, strlen(msg));
        ESP_LOGI(TAG, "已发送警报解除确认");
    });
}
