<div align="center">
  <h1>🌐 IoT PC Web Dashboard</h1>
  <p><b>一个基于纯静态前端技术构建的物联网数据监测与设备控制控制台</b></p>

  [![License](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
  [![HTML5](https://img.shields.io/badge/HTML5-E34F26?logo=html5&logoColor=white)](#)
  [![TailwindCSS](https://img.shields.io/badge/Tailwind_CSS-38B2AC?logo=tailwind-css&logoColor=white)](#)
  [![OneNet](https://img.shields.io/badge/OneNet-IoT_Platform-green)](#)
  [![PWA](https://img.shields.io/badge/PWA-Ready-purple)](#)

</div>

## 📖 项目简介

完全基于纯前端静态页面（HTML + 原生 JS + Tailwind CSS）构建的物联网管理后台。原生对接 **OneNet Studio 物联网平台**，无需任何后端服务器，即可实现云端设备的实时状态监测、历史数据查询、远程控制指令下发以及动态阈值报警等核心功能。

UI 采用深色科幻风格，支持 PC 侧边栏与移动端底部导航自适应布局，并支持 PWA 安装为本地 App。

---

## 🚀 核心功能

- **纯前端 Serverless 架构** — 零后端依赖，所有配置存储于浏览器 `localStorage`
- **实时数据监测** — 对接 OneNet 云端，Chart.js 折线图展示传感器趋势
- **远程设备控制** — 支持开关（布尔）、数值、字符串类型指令下发，含操作日志
- **智能报警管理** — 前端状态机过滤伪报警，支持独立阈值设置，异常高亮记录
- **动态数据模型** — 设置页可自由增删传感器/控制器，自定义图标、颜色、单位、数据类型
- **历史数据导出** — 查询最近 24 小时采样数据，一键导出 CSV（兼容 Excel）
- **PWA 支持** — 可安装为桌面/手机 App，Service Worker 离线缓存所有页面资源
- **移动端适配** — PC 侧边栏在手机上自动切换为底部固定导航栏

---

## 📂 项目结构

```text
iot-pc-web-main/
├── index.html          # 仪表盘首页（概览 + 报警横幅）
├── monitoring.html     # 实时环境监测（传感器卡片 + 趋势图）
├── control.html        # 设备远程控制（控制面板 + 操作日志）
├── history.html        # 历史数据查询（图表 + 表格 + CSV 导出）
├── alerts.html         # 报警记录（筛选 + 一键已读 + 清空）
├── settings.html       # 系统设置（数据模型管理 + OneNet 配置）
├── login.html          # 登录页面
├── manifest.json       # PWA 清单文件
├── sw.js               # Service Worker（离线缓存）
├── css/
│   └── theme.css       # 全局深色科幻主题（CSS 变量 + 组件样式）
├── js/
│   ├── config.js       # 核心配置管理（动态数据模型、localStorage）
│   └── onenet.js       # OneNet API 通信封装（查询 + 控制指令下发）
└── icons/
    └── icon.svg        # PWA 应用图标
```

---

## 💻 本地运行

直接双击 HTML 文件会因浏览器跨域限制无法正常工作，需通过本地服务器运行。

### 方案 A：Python（推荐）
```bash
cd "d:/ESP32/ESP32S3-main/esp32s3/iot-pc-web-main"
python -m http.server 8080
```
浏览器访问 `http://localhost:8080`

### 方案 B：VS Code Live Server 插件
在 `index.html` 上右键 → **Open with Live Server**

### 方案 C：Node.js
```bash
npx serve
```

> 默认登录账号：`admin` / `12345678`

---

## 📱 PWA 安装为 App

在 HTTPS 环境（或 localhost）下用 Chrome / Edge 访问，地址栏右侧会出现安装图标，点击即可安装为桌面或手机 App，支持离线访问。

部署到 Vercel 等平台后，手机浏览器访问同样可以"添加到主屏幕"。

---

## ☁️ 部署到公网（Vercel）

1. 将项目推送到 GitHub
2. 登录 [Vercel](https://vercel.com/) → Add New Project → 导入仓库
3. Framework Preset 选 `Other`，直接 Deploy
4. 部署完成后获得 HTTPS 公网链接，PWA 功能完整可用

---

## ⚙️ 连接 OneNet 设备

1. 运行后进入 **设置** 页面
2. 点击 **OneNet 平台配置**，填入：
   - `Product ID`（产品 ID）
   - `Device Name`（设备名称）
   - `API Token`（鉴权 Token）
3. 保存后系统自动连接真实设备并拉取数据
4. 在 **数据模型管理** 中添加传感器/控制器，Cloud Key 对应 OneNet 物模型标识符

---

## 免责声明

本软件为开源工具，仅供学习参考使用，不承担任何因使用引起的直接或间接责任。

Distributed under the [MIT License](LICENSE).
