#include "uart_monitor.h"
#include "application.h"
#include "config.h"
#include "assets/lang_config.h"
#include "board.h"
#include "display/display.h"
#include "mcp_server.h"
#include <esp_log.h>
#include <string.h>

#define TAG "UartMonitor"
#define BUF_SIZE 128

UartMonitor::UartMonitor(uart_port_t uart_num)
    : uart_num_(uart_num), task_handle_(nullptr), alert_active_(false),
      buzzer_callback_(nullptr), led_callback_(nullptr), current_floor_(1), initialized_(false) {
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

    initialized_ = true;
    ESP_LOGI(TAG, "UART 监控已启动！");
    ESP_LOGI(TAG, "GPIO配置: TX=%d, RX=%d", ALERT_UART_TX_PIN, ALERT_UART_RX_PIN);
    ESP_LOGI(TAG, "波特率: %d", ALERT_UART_BAUD_RATE);
    ESP_LOGI(TAG, "指令说明: 发送 '1' 触发警报，发送 '0' 解除警报");

    // 发送开机调试信息
    const char* init_msg = "ESP32 UART Ready\r\n";
    uart_write_bytes(uart_num_, init_msg, strlen(init_msg));
    ESP_LOGI(TAG, "已发送开机调试信息: %s", init_msg);

    // 注册 MCP 工具
    RegisterMcpTools();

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
    if (initialized_) {
        uart_driver_delete(uart_num_);
        initialized_ = false;
    }
}

void UartMonitor::RegisterMcpTools() {
    auto& server = McpServer::GetInstance();
    
    // 获取当前楼层
    server.AddTool("电梯.获取当前楼层", "获取电梯当前所在楼层",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "获取当前楼层: %d", current_floor_);
                       return current_floor_;
                   });
    
    // 去一楼
    server.AddTool("电梯.去一楼", "控制电梯前往一楼",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "收到指令：前往一楼");
                       if (SendElevatorToFloor(1)) {
                           ESP_LOGI(TAG, "电梯已前往一楼");
                           return true;
                       }
                       return false;
                   });
    
    // 去二楼
    server.AddTool("电梯.去二楼", "控制电梯前往二楼",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "收到指令：前往二楼");
                       if (SendElevatorToFloor(2)) {
                           ESP_LOGI(TAG, "电梯已前往二楼");
                           return true;
                       }
                       return false;
                   });
    
    // 去三楼
    server.AddTool("电梯.去三楼", "控制电梯前往三楼",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "收到指令：前往三楼");
                       if (SendElevatorToFloor(3)) {
                           ESP_LOGI(TAG, "电梯已前往三楼");
                           return true;
                       }
                       return false;
                   });
    
    // 去四楼
    server.AddTool("电梯.去四楼", "控制电梯前往四楼",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "收到指令：前往四楼");
                       if (SendElevatorToFloor(4)) {
                           ESP_LOGI(TAG, "电梯已前往四楼");
                           return true;
                       }
                       return false;
                   });
    
    // 去指定楼层（带参数）
    server.AddTool("电梯.去指定楼层", "控制电梯前往指定楼层（1-4楼）",
                   PropertyList({
                       Property("楼层", kPropertyTypeInteger, 1, 4)
                   }), [this](const PropertyList& properties) {
                       int floor = properties["楼层"].value<int>();
                       ESP_LOGI(TAG, "收到指令：前往%d楼", floor);
                       if (SendElevatorToFloor(floor)) {
                           ESP_LOGI(TAG, "电梯已前往%d楼", floor);
                           return true;
                       }
                       return false;
                   });
    
    // 风扇控制工具
    server.AddTool("风扇.打开", "打开风扇",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "收到指令：打开风扇");
                       if (SendFanCommand("3")) {
                           ESP_LOGI(TAG, "风扇已打开");
                           return true;
                       }
                       return false;
                   });
    
    server.AddTool("风扇.关闭", "关闭风扇",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGI(TAG, "收到指令：关闭风扇");
                       if (SendFanCommand("4")) {
                           ESP_LOGI(TAG, "风扇已关闭");
                           return true;
                       }
                       return false;
                   });
    
    // 紧急求救工具
    server.AddTool("电梯.紧急求救", "电梯紧急求救，当用户遇到危险情况时使用，如被困电梯、电梯故障、有人推电动车进入电梯、喊救命等情况",
                   PropertyList(), [this](const PropertyList&) {
                       ESP_LOGW(TAG, "收到紧急求救指令！");
                       if (SendEmergencySignal()) {
                           ESP_LOGW(TAG, "紧急求救信号已发送");
                           return true;
                       }
                       return false;
                   });
    
    ESP_LOGI(TAG, "电梯、风扇和紧急求救 MCP 工具注册完成");
}

bool UartMonitor::SendElevatorToFloor(int floor) {
    if (!initialized_) {
        ESP_LOGE(TAG, "UART 未初始化，无法发送指令");
        return false;
    }
    
    // 检查楼层是否有效
    if (!IsValidFloor(floor)) {
        ESP_LOGW(TAG, "无效的楼层: %d，只支持1-4楼", floor);
        return false;
    }
    
    // 构建指令: "F:1", "F:2" 等，不需要换行符
    char cmd[8];
    snprintf(cmd, sizeof(cmd), "F:%d", floor);
    
    int len = uart_write_bytes(uart_num_, cmd, strlen(cmd));
    if (len < 0) {
        ESP_LOGE(TAG, "UART 发送失败");
        return false;
    }
    
    current_floor_ = floor;
    ESP_LOGI(TAG, "已发送楼层指令: %s", cmd);
    return true;
}

bool UartMonitor::SendFanCommand(const char* cmd) {
    if (!initialized_) {
        ESP_LOGE(TAG, "UART 未初始化，无法发送指令");
        return false;
    }
    
    int len = uart_write_bytes(uart_num_, cmd, strlen(cmd));
    if (len < 0) {
        ESP_LOGE(TAG, "UART 发送失败");
        return false;
    }
    
    ESP_LOGI(TAG, "已发送风扇指令: %s", cmd);
    return true;
}

bool UartMonitor::SendEmergencySignal() {
    if (!initialized_) {
        ESP_LOGE(TAG, "UART 未初始化，无法发送指令");
        return false;
    }
    
    const char* cmd = "5";
    int len = uart_write_bytes(uart_num_, cmd, strlen(cmd));
    if (len < 0) {
        ESP_LOGE(TAG, "UART 发送失败");
        return false;
    }
    
    ESP_LOGW(TAG, "已发送紧急求救信号: %s", cmd);
    return true;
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

    if (led_callback_) {
        ESP_LOGI(TAG, "WS2812B 红色闪烁");
        led_callback_(true);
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

    if (led_callback_) {
        ESP_LOGI(TAG, "WS2812B 停止闪烁");
        led_callback_(false);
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
