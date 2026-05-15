# UART + LVGL 控制面板 - 任务规划

## 整体目标

在 ESP32-P4 上使用 LVGL v9 创建一个三页面的触摸控制面板，通过 UART 串口与 ESP32-S3 进行双向有线通信。

## 硬件连接

| ESP32-P4 | ESP32-S3 |
|----------|----------|
| GPIO20 (TX) | RX |
| GPIO21 (RX) | TX |
| GND | GND |

UART 参数：115200-8N1，无流控。

---

## 数据协议设计

### UART 帧格式

```
[Type 1字节] [DataLen 1字节] [Data 0~255字节]
```

- Type: 命令/数据类型（见下方定义）
- DataLen: 数据负载字节数（0 表示无数据）
- Data: 实际数据（大端序，多字节值高位在前）

### 方向：ESP32-P4 → ESP32-S3（控制指令）

| 类型字节 | 含义 | 数据长度 | 数据说明 |
|---------|------|---------|---------|
| `0x01` | 电梯去1楼 | 0 | 无数据 |
| `0x02` | 电梯去2楼 | 0 | 无数据 |
| `0x03` | 电梯去3楼 | 0 | 无数据 |
| `0x04` | 电梯去4楼 | 0 | 无数据 |
| `0x10` | 报警 | 0 | 无数据 |
| `0x20` | 风扇控制 | 1 字节 | 0=关, 1=低, 2=中, 3=高 |
| `0x30` | 灯开关(预留) | 1 字节 | 0=关, 1=开 |

### 方向：ESP32-S3 → ESP32-P4（传感器数据）

| 类型字节 | 含义 | 数据长度 | 数据说明 |
|---------|------|---------|---------|
| `0x01` | 当前电梯楼层 | 1 字节 | 1~4 |
| `0x81` | 温度 | 2 字节 | int16，单位 0.1℃（例：255 = 25.5℃）|
| `0x82` | 湿度 | 2 字节 | uint16，单位 0.1%（例：653 = 65.3%）|
| `0x83` | 气体浓度 | 2 字节 | uint16，单位 ppm |

---

## 软件架构

```
┌─────────────────────────────────────────────────────────┐
│  main.c (入口)                                          │
│  ├─ 初始化 NVS                                          │
│  ├─ 调用 lvgl_adapter_init() → 初始化屏幕+触摸          │
│  ├─ 调用 uart_init()          → GPIO20/21, 115200      │
│  ├─ 创建 LVGL 页面 + lv_timer 轮询 UART                 │
│  └─ 进入 main loop（LVGL 任务自动运行）                  │
├─────────────────────────────────────────────────────────┤
│  protocol.h/c (协议层，供两端共用)                       │
│  ├─ 命令/数据类型常量定义                                │
│  └─ protocol_get_data_len() 辅助函数                     │
├─────────────────────────────────────────────────────────┤
│  uart_adapter.c/h (UART 驱动封装)                        │
│  ├─ uart_init()           初始化 UART1                   │
│  ├─ uart_send()           发送一帧                       │
│  ├─ uart_register_recv_cb()  注册接收回调                │
│  └─ uart_process_rx()     lv_timer 周期调用，解析帧      │
├─────────────────────────────────────────────────────────┤
│  ui/ (LVGL 界面，待实现)                                 │
│  ├─ ui_page_elevator.c    电梯控制页面                   │
│  ├─ ui_page_device.c      设备控制页面                   │
│  ├─ ui_page_sensor.c      传感器数据显示页面             │
│  └─ ui_nav.c              底部标签栏 + 页面切换          │
└─────────────────────────────────────────────────────────┘
```

### 数据流

```
UART RX 中断 → 驱动环形缓冲区
                    │
                    ▼
lv_timer (每 50ms) → uart_process_rx() → 状态机解析帧 → 回调 on_uart_recv()
                    │                                      │
                    ▼                                      ▼
              uart_send() ← LVGL 事件              更新 LVGL 控件
```

---

## 实施步骤

### 步骤 1：UART 通信层 ✅ 已完成

**文件：** `main/protocol.h`, `main/protocol.c`, `main/uart_adapter.h`, `main/uart_adapter.c`

- [x] `protocol.h` — 定义所有命令/数据类型常量
- [x] `protocol.c` — `protocol_get_data_len()` 辅助函数
- [x] `uart_adapter.h` — 暴露 `uart_init()`, `uart_send()`, `uart_process_rx()` 接口
- [x] `uart_adapter.c` — UART1 驱动（GPIO20=TX, GPIO21=RX, 115200）
- [x] `main.c` — 集成测试界面 + lv_timer 轮询 UART

**帧格式：** `[Type 1B][DataLen 1B][Data N B]`
**接收方式：** 三态状态机（WAIT_TYPE → WAIT_LEN → WAIT_DATA）
**接收触发：** lv_timer 每 50ms 调用 `uart_process_rx()` 从 UART 环形缓冲区读字节

### 步骤 2：LVGL 导航框架

**文件：** `main/ui/ui_nav.c` + `main/ui/ui_nav.h`

- [ ] 创建 3 个独立的 `lv_obj_t *screen` 页面对象
- [ ] 创建底部标签栏（3 个按钮：电梯控制 / 设备控制 / 传感器数据）
- [ ] 实现页面切换逻辑（`lv_screen_load()`）
- [ ] 标签栏上高亮当前页面

### 步骤 3：电梯控制页面

**文件：** `main/ui/ui_page_elevator.c` + `main/ui/ui_page_elevator.h`

- [ ] 创建 4 个楼层按钮（F1/F2/F3/F4），2×2 大按钮布局
- [ ] 创建 1 个报警按钮（红色，右下角）
- [ ] 每个按钮点击时调用 `uart_send()` 发送对应指令
- [ ] 添加当前楼层显示区域

### 步骤 4：设备控制页面

**文件：** `main/ui/ui_page_device.c` + `main/ui/ui_page_device.h`

- [ ] 风扇控制开关 + 档位选择
- [ ] 灯光开关（预留，事件回调暂不操作 WS2812）
- [ ] 发送控制指令时调用 `uart_send()`

### 步骤 5：传感器数据显示页面

**文件：** `main/ui/ui_page_sensor.c` + `main/ui/ui_page_sensor.h`

- [ ] 温度显示（大字号数字 + ℃ 单位）
- [ ] 湿度显示（大字号数字 + % 单位）
- [ ] 气体浓度显示
- [ ] 电梯当前楼层显示
- [ ] 接收回调中更新这些显示值

### 步骤 6：整合

**文件：** `main/main.c`（修改）

- [ ] 用 ui_nav 替换当前测试界面
- [ ] 统一管理 UART 接收回调与页面数据更新

### 步骤 7：（后续）WS2812 彩灯

**文件：** `main/ws2812.c` + `main/ws2812.h`

- [ ] 空函数框架，预留接口

---

## 重要提醒

1. **LVGL 线程安全**：`uart_process_rx()` 在 lv_timer 中调用，lv_timer 运行在 LVGL 任务上下文，因此接收回调中可以直接操作 LVGL 控件
2. **UART 帧同步**：状态机通过 Type-Len-Data 三级结构自动同步，无需额外帧头
3. **中断安全**：`uart_send()` 直接写 UART FIFO，可在 LVGL 事件回调中安全调用
4. **波特率**：115200 对于简单指令和传感器数据绰绰有余
