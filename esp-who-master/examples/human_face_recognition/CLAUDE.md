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

## WebRTC 音频通话集成

### 依赖和目录结构
- **工作组件**：`esp-webrtc-solution/` — 被 `main/idf_component.yml` 引用，**不能删除**
- **参考源码**：`esp-webrtc-solution-v1.2.0/` — 门铃 demo 的完整可工作版本，可删除
- 从门铃 demo 复用了：`network.c/h`、`common.h`、`board.c`、`sys_state.h`、信令/协议定义
- 新增了：`main/webrtc/webrtc.cpp`、`main/webrtc/webrtc.h`、`main/ui/ui_call.cpp`、`main/ui/ui_call.hpp`

### WiFi 配置（ESP32-P4 用 C6 从芯片提供 WiFi）
P4 没有原生 WiFi，通过 SDIO 连接 C6 芯片走 `esp_wifi_remote` + `esp_hosted`。必须设置：
- `CONFIG_ESP_HOST_WIFI_ENABLED=n` — **关掉宿主 WiFi**（P4 没有 WiFi 硬件，必须用远程 WiFi）
- `CONFIG_ESP_WIFI_REMOTE_IS_DISABLED=n` + `CONFIG_ESP_WIFI_REMOTE_FORCE_DISABLED=n` — **开启 WiFi Remote**
- `CONFIG_ESP_WIFI_IRAM_OPT=n` + `CONFIG_ESP_WIFI_RX_IRAM_OPT=n` + `CONFIG_ESP_WIFI_SLP_IRAM_OPT=n` — **关掉所有 IRAM 优化**（PHY 在 C6 上，P4 调用 PHY IRAM 函数 → 空指针崩溃 MEPC=0x00000000）

### 链接错误：`cannot move location counter backwards`
sdkconfig 中 `CONFIG_SPIRAM_XIP_FROM_PSRAM=y` 把整个 flash rodata 映射到 PSRAM 地址空间（`drom_seg` = 64MB）。WiFi 预编译库（`libesp_wifi.a` 等）携带 ~12KB 的 `.rodata_wlog_*` 调试字符串，放在 `.flash.rodata_noload` 区域的 `_rodata_reserved_end` **之前**，导致后续 `.ext_ram.dummy` 计算出的 BSS 起始地址比当前位置小，linker 报错。

**修复**：修改 `build/esp-idf/esp_system/ld/sections.ld`，把 `_rodata_reserved_end = .;` 移到 `*(.rodata_wlog_*)` 行之后。模板文件 `sections.ld.in` 同步修改，防止 `idf.py reconfigure` 后回退。

### 音频硬件初始化问题

#### I2C 总线冲突（BSP × Codec）
- BSP 在 I2C 端口 1（GPIO7/8）创建总线给 GT911 触摸
- 音频 codec（ES8311）的 `board_cfg.txt` 写 `i2c: {sda: 7, scl: 8}` 默认映射到端口 0
- `codec_init.c` 中 `_i2c_init(0)` 在端口 0 创建新 I2C 总线 → 覆盖 BSP 的总线 → 触摸失效
- **修复**（`codec_init.c`）：在 `_i2c_init()` 和 `get_i2c_bus_handle()` 中添加跨端口 I2C 总线搜索逻辑——端口 0 没总线就去端口 1 找 BSP 的，复用已有句柄而非新建

#### ES8311 静音/PA 不工作
- `es8311_open()` 只配置芯片但不取消静音，`es8311_enable()` 才负责开 PA（GPIO53）+ 取消静音，但 ESP-IDF 的 `esp_codec_dev` 层**从不调用 `codec_if->enable()`**
- **修复**（`webrtc.cpp:buildMedia()`）：在音频管道构建完成后手动调 `esp_codec_dev_set_out_mute(false)` + `esp_codec_dev_set_in_mute(false)` + `gpio_set_level(GPIO_NUM_53, 1)` 补上缺失的 enable 操作

#### 音频编解码器未注册
- OPUS 解码器虽然 sdkconfig 里 `CONFIG_AUDIO_DECODER_OPUS_SUPPORT=y`，但运行时需要显式调用 `esp_audio_dec_register_default()` 和 `esp_audio_enc_register_default()` 才能注册
- **修复**：在 `buildMedia()` 开头调用这两个注册函数

### WebRTC 信令和通话流程

当前实现仿照门铃 demo 的模式：
```
开机 → 音频 codec 初始化 |→ Dashboard（管道就绪）
按 ALARM → 生成房间号 → joinRoom → buildMedia → 通话界面（RING 按钮）
按 RING → sendRing("RING") → 网页端响门铃
中心 ACCEPT → P2P 音频连接建立
中心 OPEN_DOOR → P4 发送 UART CMD:DOOR=1 → 回复 DOOR_OPENED
END CALL 或中心挂断 → stop() → 释放 WebRTC → System recovering → Dashboard
```

### 摄像头和视频状态（未完成）

**当前状态**：纯音频通话已稳定，视频暂未集成。

**阻塞原因**：ESP-WHO 在 `frame_cap_pipeline.cpp` 把摄像头锁为 `V4L2_PIX_FMT_RGB565`（人脸识别模型 + LCD 需要 RGB565），而 WebRTC 的 H264 编码器需要 YUV420 输入。中间缺一个色彩转换（RGB565→YUV420），`esp_capture` 的 GMF 管道自动协商不会插入转换器。

**已验证不可行的方案**：
1. 删 ESP-WHO 管线重建 WebRTC 管线 → `who_task.cpp` double-free 崩溃（`WhoRecognitionAppLCD` 和 `WhoFrameCap` 共享 LCD 显示节点，不能单独删除其中一个）
2. 只暂停 ESP-WHO、复用 `/dev/video0` → 能拿到 RGB565 帧但 `VID_PIPE_NEGO: Not support format h264`

**可行但需开发的两条路**：
- A：改 `esp_capture` 的管道协商代码（`gmf_capture_video_pipeline_nego.c`），在原始格式下插入 PPA 色彩转换器
- B：重构 ESP-WHO，把模型加载（常驻）和摄像头初始化（按需切换格式）拆开

### 门铃 Demo 移植参考（整合自 TROUBLESHOOTING.md）

#### H264 硬件编码 Bug（`esp_video_codec v0.5.5`）
- `esp_video_enc_h264.c` 中 `hw_h264_open()` 直接把 FOURCC 值（`0x5645554F`）赋给 `pic_type`（应是一个小整数的 enum），导致 `0x5645554F == 2` 永远 false → H264 编码失败、无视频
- 软件编码器路径有 `get_h264_raw_format()` 做转换，硬件路径漏掉了
- **修复**：手动改 `managed_components/espressif__esp_video_codec/src/encoder/esp_video_enc_h264.c`，给硬件路径也加上格式转换函数。**不要 `fullclean`**，否则 `managed_components` 被重置回官方版本

#### 初始化顺序（必须严格遵守）
```
media_lib_add_default_adapter()  ← 1. 必须最先
esp_capture_set_thread_scheduler()
media_lib_thread_set_schedule_cb()
init_board()                     ← 2. 音频 codec 硬件
media_sys_buildup()              ← 3. 注册编解码器 + 构建管道
network_init()                   ← 4. WiFi 连接
while(1) { query_webrtc() }      ← 5. 主循环
```

#### 关键线程栈配置（栈太小必 crash）
| 线程 | 最小栈 | 优先级 | 核心 |
|------|--------|--------|------|
| `pc_task`（PeerConnection） | 25KB | 18 | 1 |
| `aenc_0`（OPUS 编码） | 40KB | 10 | 1 |
| `AUD_SRC`（音频采集） | 默认 | 15 | — |

#### 信令方案
| 方案 | `signaling_impl` | 适用场景 |
|------|------------------|----------|
| AppRTC 云 | `esp_signaling_get_apprtc_impl()` | 当前使用，依赖 Espressif 公网服务器 |
| ESP32 自建 | `esp_signaling_get_http_impl()` | 局域网独立运行 |

#### 内存和分区
- 工厂分区已从 7000K → 7680K → 8192K（加了 H264/OPUS 编码库后固件约 7.8MB）
- PSRAM 已启用且 XIP 映射 flash 内容到 PSRAM（`CONFIG_SPIRAM_XIP_FROM_PSRAM=y`）
