# CLAUDE.md

本文件为 Claude Code (claude.ai/code) 在此仓库中工作时提供指导。

## 构建命令

**每次新开 PowerShell 终端必须先设置这 3 个环境变量：**
```powershell
$Env:IDF_EXTRA_ACTIONS_PATH = "D:\ESP32\ESP32S3-main\esp-who-master\tools"
$Env:SDKCONFIG_DEFAULTS = "sdkconfig.bsp.esp32_p4_function_ev_board"
$Env:IDF_TARGET = "esp32p4"
```

构建：`idf.py build`
清理后构建：`Remove-Item -Recurse -Force build; idf.py build`
烧录：`idf.py flash`
串口监控：`idf.py monitor`

## 目标硬件

- **芯片**：ESP32-P4 版本 **v1.3**（不是 v3.x ECO5）
- **芯片版本 sdkconfig 设置**：`CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y`，`CONFIG_ESP32P4_REV_MIN_100=y`
- **LCD**：1024×600 MIPI DSI（EK79007 控制器），RGB565 颜色格式
- **摄像头**：SC2336 MIPI CSI
- **PSRAM**：32MB，200MHz，hex/octal 模式
- **Flash**：16MB，QIO 模式
- **触摸**：GT911

## 架构

### ESP-WHO 框架（`components/`）
本项目使用 esp-who 基于任务的管线框架。关键组件：
- `who_frame_cap/` — 摄像头帧捕获管线（WhoFrameCap + 节点: FetchNode、DecodeNode、PPAResizeNode）
- `who_detect/` — 人脸检测（WhoDetect 封装 esp-dl 模型）
- `who_recognition/` — 人脸识别（WhoRecognition 封装 esp-dl 模型 + face.db）
- `who_task/` — 基于 FreeRTOS 的任务框架（WhoTask、WhoTaskGroup），支持暂停/恢复
- `who_frame_lcd_disp/` — LVGL canvas 显示：调用 `lv_canvas_set_buffer()` 将摄像头帧缓冲直接赋给 canvas
- `who_peripherals/who_lcd/` — LVGL 端口初始化，通过 `bsp_display_start_with_config` 完成

### 我们的 UI 层（`main/ui/`）
**状态机**：`UIManager` 通过 `lv_screen_load()` 管理 3 个 LVGL 屏幕：
1. `UIBootScreen` — 开机动画（logo 淡入 → 打字机文字 → 终端日志 → 淡出）
2. `UIDashboard` — 电梯控制面板（左：状态 + 楼层按钮，中：井道 HUD + 波形图，右：环境 + 控制按钮）
3. 人脸识别屏幕（lvgl_port 创建的默认屏幕）— 现有的 `WhoRecognitionAppLCD` 在此运行

**关键初始化顺序**：显示必须先初始化，然后才能调用任何 LVGL 函数。
- `WhoRecognitionAppLCD` → `WhoLCD::init()` → `bsp_display_start_with_config()` → `lv_init()`
- 在 `lv_init()` 之前调用 `lv_obj_create(NULL)` 或 `lv_screen_load()` 会导致 LVGL 在 `lv_obj_create` 中卡死。

### 仪表盘与人脸识别之间的屏幕切换
- 人脸识别 App 在启动时创建一次，然后 `run()` + 立刻 `pause()`
- FACE ID 按钮：`m_face_id_app->resume()` + `lv_screen_load(face_id_screen)` + 添加返回按钮
- 返回按钮：`m_face_id_app->pause()` + `lv_screen_load(dashboard_screen)`
- **绝不能 `delete` 人脸 App** — 其析构函数会调用 `bsp_display_stop()` 关闭 LCD

### 关键文件
| 路径 | 作用 |
|------|------|
| `main/app_main.cpp` | 入口：挂载文件系统，创建帧捕获管线，启动 UIManager |
| `main/ui/ui_manager.cpp` | 状态机，屏幕切换，返回按钮 |
| `main/ui/ui_boot.cpp` | 开机动画，使用图片 logo + 定时阶段 |
| `main/ui/ui_dashboard.cpp` | 三栏电梯仪表盘，实时波形图 + 轿厢动画 |
| `main/ui/ui_colors.hpp` | 共享颜色、字体宏（`UI_CYAN`、`UI_FONT_LARGE` 等） |
| `main/ui/ui_uart.cpp` | 串口通信（UARTLink 单例，RX 任务，协议解析，诊断日志） |
| `main/ui/ui_uart.hpp` | 串口通信头文件（回调注册接口，DangerLevel 枚举） |

## LVGL 详情

- **版本**：LVGL 9.4.0
- **可用字体**：`lv_font_montserrat_14`（内置），`montserrat_bold_20`，`montserrat_bold_26`（who_lvgl_utils 中自定义字体）
- **字体宏**：`UI_FONT_SMALL`（14号），`UI_FONT_MED`（bold_20），`UI_FONT_LARGE`（bold_26）
- **LVGL 9.x API 注意事项**：
  - `lv_line_set_points()` 使用 `lv_point_precise_t`（不是 `lv_point_t`）
  - `lv_txt_get_width()` 是 V8 兼容宏；改用 `lv_obj_get_width(label)` 替代
  - `lv_screen_load(obj)` / `lv_screen_active()` — 屏幕管理
  - `lv_obj_create(NULL)` 创建一个新屏幕
- **内存**：LVGL 已从 `LV_USE_BUILTIN_MALLOC` 切换到 `LV_USE_CLIB_MALLOC`，使用 PSRAM 堆代替 64KB 内部 DRAM 缓冲区

## SDK Config 调整（sdkconfig）

在默认配置基础上需要手动修改的项：
- `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` + `CONFIG_ESP32P4_REV_MIN_100=y`（v1.3 芯片）
- `CONFIG_LV_USE_CLIB_MALLOC=y` 替代 `CONFIG_LV_USE_BUILTIN_MALLOC`（LVGL 使用 PSRAM）
- `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y`（防止 BSS 溢出）
- `CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=16384`（从 32768 减少）
- `CONFIG_ESP_TASK_WDT_TIMEOUT_S=30`（从 5 秒增加到 30 秒，给模型加载留足时间）

## 已知坑点

1. **默认配置文件会覆盖设置**：CMake 过程中会加载 `sdkconfig.bsp.esp32_p4_function_ev_board` 作为默认配置 — `fullclean` 后手动修改的 sdkconfig 可能丢失
2. **任务看门狗**：`new WhoRecognitionAppLCD()` 中模型加载会阻塞主任务 5-8 秒不释放 CPU；TWDT 超时已增加到 30 秒
3. **禁止在显示初始化前调用 LVGL**：`lv_obj_create(NULL)` 和 `lv_screen_load()` 需要先执行 `lv_init()`（在 `bsp_display_start_with_config` 内部调用）
4. **C 变量名不能以数字开头**：LVGL 图片转换器生成的 hash 名称如 `85c9...` 必须加字母前缀重命名
5. **图片 include 路径**：生成的 `.c` 文件使用 `#include "lvgl/lvgl.h"` 无法找到 — 需改为 `#include "lvgl.h"`
6. **BSP 扩展**：`IDF_EXTRA_ACTIONS_PATH` 环境变量加载 `tools/bsp_ext.py`，该脚本会校验 BSP 选择是否与 `SDKCONFIG_DEFAULTS` 匹配
7. **LVGL 不是线程安全的**：任何非 `taskLVGL` 任务中调用 LVGL API 必须用 `bsp_display_lock(0)` / `bsp_display_unlock()` 包裹
8. **UART 引脚选择**：禁止使用 GPIO19/20（ESP32-P4 USB OTG 专用引脚）。RX 引脚必须配置内部上拉防止浮空
9. **UART RX 任务必须显式 yield**：无数据时调用 `vTaskDelay(1)`，否则 IDLE 任务饿死触发 TWDT

## UART 串口通信（`main/ui/ui_uart.cpp`）

### 架构
- **通信双方**：ESP32-P4（本机）↔ ESP32-S3（副机）
- **物理层**：UART1，TX=GPIO4，RX=GPIO5，115200 8N1，无流控
- **协议**：文本行协议 `TYPE:KEY=VALUE\n`
- **设计模式**：`UARTLink` 单例 + `std::function` 回调
- **RX 任务**：FreeRTOS 任务 `uart_rx`，优先级 3，栈 4096 字节

### 协议格式
| 方向 | 类型 | 示例 | 含义 |
|------|------|------|------|
| P4→S3 | `CMD:FLOOR=3` | 发送目标楼层 | 电梯控制 |
| P4→S3 | `CMD:ALARM` | 发送警报 | 紧急按钮 |
| P4→S3 | `CMD:LIGHT=1` | 灯光开关 | 1=开/0=关 |
| P4→S3 | `CMD:FAN=1` | 风扇开关 | 1=开/0=关 |
| S3→P4 | `DATA:TEMP=25` | 温度数据 | 环境传感器 |
| S3→P4 | `DATA:HUM=60` | 湿度数据 | 环境传感器 |
| S3→P4 | `DATA:GAS=120` | 气体浓度 | 环境传感器 |
| S3→P4 | `DATA:FLOOR=2` | 当前楼层 | 电梯状态 |
| S3→P4 | `DATA:DANGER=1` | 危险等级 | 0=NORMAL/1=WARNING/2=DANGER |

### 初始化时序（重要）
UART 初始化必须在 **boot 动画完成后**、dashboard 显示时进行，不能更早。原因见下方 Bug 记录。

```cpp
// ui_manager.cpp — switchToDashboard()
static bool uart_inited = false;
if (!uart_inited) {
    UARTLink::instance().init();  // boot 完成、display 稳定后才初始化
    uart_inited = true;
}
```

### UART 回调注册（UIDashboard 构造函数）
5 个回调全部注册在 `ui_dashboard.cpp` 构造函数中。**每个回调必须用 `bsp_display_lock(0)` / `bsp_display_unlock()` 包裹**，因为这些回调在 `uart_rx` 任务（CPU1）上下文中执行，而 LVGL 运行在 `taskLVGL`（CPU0）上。

### 诊断日志
RX 任务每 10 秒输出统计：`bytes rx / lines / overflows / timeout-flushes / buf pos`。
每条接收行输出完整解析链路：原始行 → 解析字段 → 回调触发/未触发原因。

## UART 联调中遇到的 Bug 及解决记录

### Bug 1：烧录后白屏
**现象**：Flash 后 LCD 显示全白，boot 动画不出现。

**根因**：`UARTLink::init()` 被放在 `UIManager::init()` 的 Step 4（boot 动画的 `switchToBoot()` 之前）。LVGL 渲染管道刚启动，UART 初始化的硬件操作（GPIO 配置、ISR 安装）在 display 关键初始化窗口期内引入干扰。

**修复**：将 `UARTLink::init()` 移到 `switchToDashboard()` 中（boot 动画播放完毕 ~6.7 秒后才执行）。

### Bug 2：烧录正常但 RST 后白屏
**现象**：Flash 后首次运行正常，按 RST 键热复位后白屏。Flash 其他程序再 Flash 回来又能正常一次。

**根因**：原 UART 引脚使用了 GPIO20（TX）和 GPIO21（RX）。GPIO20 是 ESP32-P4 的 **USB OTG D+ 专用引脚**（BSP 中定义为 `BSP_USB_POS`），连接片上 USB PHY。热复位（RST）时：
- 外部芯片（EK79007 LCD 控制器、PSRAM）**不掉电**，状态保留
- USB PHY 在热复位后可能保留部分状态，GPIO20 作为 UART TX 输出时干扰到同一硅片上的 MIPI DSI 控制器
- LVGL 被干扰后不渲染，PSRAM 中 framebuffer 保留上次的白屏内容
- Flash 操作通过 RTS/DTR 做了完整电源复位，所以冷启正常

**修复**：改用 GPIO4（TX）和 GPIO5（RX），这两个引脚完全空闲，不与任何 BSP 外设冲突。

**教训**：ESP32 的 RST 按键是热复位，板上外部芯片不掉电。如果遇到"冷启正常热复位异常"的问题，优先怀疑硬件状态残留。

### Bug 3：RX 收到数据但不解析（buffer pos 累加，0 lines）
**现象**：
```
RX stats: 11 bytes rx, 0 lines parsed, buffer pos=11
RX stats: 22 bytes rx, 0 lines parsed, buffer pos=22
```
每次发送 `DATA:HUM=60`（11 字节），pos 准确增加但 lines 始终为 0。

**根因**：接收代码只在遇到 `\n` 时才调用 `parseLine()`。发送方没有在数据末尾加换行符，数据永远堆积在缓冲区。

**修复**：增加 500ms 超时刷新机制 — 如果缓冲区有数据且超过 500ms 无新字节到达，自动将当前缓冲区内容作为完整一行解析，并打 WARNING 日志提示发送方缺少 `\n`。

**教训**：通信协议必须双方约定好帧分隔符。接收端应同时支持标准换行和超时刷新两种模式。

### Bug 4：任务看门狗触发（IDLE1 饿死，30 秒后复位）
**现象**：
```
E (52666) task_wdt: Task watchdog got triggered.
E (52666) task_wdt:  - IDLE1 (CPU 1)
E (52666) task_wdt: CPU 1: uart_rx
```
每 30 秒左右屏幕闪烁（系统被看门狗复位）。

**根因**：GPIO5（RX）浮空。引脚电平不确定 → UART 硬件持续检测到噪声 → 误判为起始位 → 产生帧错误中断 → ISR 反复唤醒 `uart_rx` 任务 → `uart_read_bytes` 返回 -1 但立即被再次唤醒 → CPU1 被 `uart_rx` 占满 → IDLE1 永远得不到 CPU → TWDT 触发。

**修复**：
1. `gpio_set_pull_mode(GPIO_NUM_5, GPIO_PULLUP_ONLY)` — 内部上拉消除浮空，从源头消灭噪声
2. `vTaskDelay(1)` — 当 `uart_read_bytes` 返回 ≤0 时显式 yield，作为最后的安全网

### Bug 5：RX 数据解析成功但回调崩溃
**现象**：
```
I (22598) UARTLink: RX parsed: type='DATA' key='FLOOR' value=2 hasValue=1
// ← 应该出现的 "RX → callback: FLOOR=2" 消失了！
E (52666) task_wdt: Task watchdog got triggered
```
解析完全正确，但 `m_floor_cb(value)` 调用后永不返回，导致后面的 `ESP_LOGI` 永远不执行。

**根因**：LVGL **不是线程安全的**。`uart_rx` 运行在 CPU1，回调中调用了 `selectFloor()` → `lv_obj_set_style_bg_color()` 等大量 LVGL API。同时 CPU0 上的 `taskLVGL` 也在操作 LVGL 内部数据结构。两个核并发访问 → 死锁/崩溃 → 回调不返回 → RX 任务卡死 → IDLE1 饿死 → TWDT。

**修复**：5 个 UART 回调全部用 `bsp_display_lock(0)` / `bsp_display_unlock()` 包裹，确保与 `taskLVGL` 互斥。关键代码模式：
```cpp
uart.setFloorCallback([this](int v) {
    if (v >= 1 && v <= 4 && v != m_current_floor + 1) {
        bsp_display_lock(0);
        selectFloor(v);        // LVGL 操作全在锁内
        bsp_display_unlock();
    }
});
```

**教训**：跨任务访问 LVGL 必须加锁，不能有任何例外。即使是简单的 `lv_label_set_text()` 也不安全。

### UART 安全开发检查清单
- [ ] 不使用 GPIO19/20（USB 引脚）
- [ ] RX 引脚配置内部上拉（`gpio_set_pull_mode`）
- [ ] RX 任务无数据时显式 yield（`vTaskDelay(1)`）
- [ ] 所有 LVGL 回调包裹 `bsp_display_lock/unlock`
- [ ] UART 初始化在 display 稳定后进行
- [ ] 发送端和接收端统一帧分隔符（`\n`）
- [ ] 通信模块有足够的诊断日志
