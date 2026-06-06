# ESP32 电子书阅读器 — 项目书

## 项目概述

基于 ESP32-C3 的便携式电子书阅读器，搭载 128×32 OLED 显示屏，支持旋转编码器翻页、WiFi 无线传书、PC 端串口遥控。内置《三体》等 7 本预装书籍，可通过浏览器上传自定义 txt 文件。

---

## 硬件清单

| 组件 | 型号/规格 | 用途 |
|------|----------|------|
| 主控 | ESP32-C3-DevKitM-1 (RISC-V 160MHz) | 核心处理 |
| 屏幕 | SSD1306 128×32 OLED (I2C) | 显示 2 行 × 8 字 |
| 旋转编码器 | KY-040 (CLK/DT/SW) | 翻页 + 确认 |
| 按钮 | 轻触开关 | 返回键 (带长按开关机) |
| 连接线 | 杜邦线若干 | 电路连接 |

## 引脚连接

| ESP32-C3 引脚 | 连接设备 | 功能 |
|--------------|---------|------|
| GPIO 8 | SSD1306 SCL | I2C 时钟 |
| GPIO 9 | SSD1306 SDA | I2C 数据 |
| GPIO 2 | 编码器 CLK | 旋转检测 A |
| GPIO 3 | 编码器 DT | 旋转检测 B |
| GPIO 10 | 编码器 SW | 按下确认 |
| GPIO 4 | 轻触按钮 | 返回 / 长按开关机 |

---

## 软件架构

### 技术栈

| 层级 | 技术 |
|------|------|
| 构建系统 | PlatformIO |
| 框架 | Arduino (ESP32 Core 3.x) |
| 编译器 | RISC-V GCC 8.4.0 |
| 显示驱动 | U8g2 (硬件 I2C, 800kHz) |
| 文件系统 | LittleFS (2.44MB 用户分区) |
| 无线通信 | WiFi 802.11b/g/n (AP 模式) |
| PC 控制 | Python 3 + tkinter + pyserial |

### 依赖库

| 库名 | 版本 | 用途 |
|------|------|------|
| `olikraus/U8g2` | ≥2.34.22 | OLED 显示驱动 (含中文字体) |
| `mathertel/OneButton` | ≥2.6.1 | 按键消抖/长按检测 (预留) |
| `WiFi` | 内置 | ESP32 WiFi AP 模式 |
| `LittleFS` | 内置 | Flash 文件存储 |
| `Wire` | 内置 | 硬件 I2C 通信 |

### 分区表

ESP32-C3 4MB Flash 划分为：

| 分区名 | 偏移 | 大小 | 类型 | 说明 |
|--------|------|------|------|------|
| nvs | 0x9000 | 20KB | data/nvs | WiFi 配置存储 |
| otadata | 0xE000 | 8KB | data/ota | OTA 数据 |
| app0 | 0x10000 | 1.5MB | app/ota_0 | 固件程序 |
| spiffs | 0x190000 | 2.44MB | data/spiffs | LittleFS 用户文件 |

### 程序结构

```
setup()
├── Serial 初始化 (115200, 串口遥控)
├── Wire.begin(SDA, SCL)     硬件 I2C 初始化
├── u8g2.begin()               显示屏初始化
├── Wire.setClock(800kHz)     高速 I2C
├── GPIO / 中断初始化          编码器 + 按键
├── LittleFS.begin()           挂载文件系统
└── draw()                     首次绘制

loop()
├── handleClient()             WiFi HTTP 服务器 (仅 WiFi 开启时)
├── 串口命令解析               PC 遥控 (w/s/空格/b/p)
├── 编码器轮询                 翻页 / 光标移动
├── 按键状态机                 短按确认/返回, 长按开关机
└── draw()                     仅当 redraw==true 时刷新屏幕
```

---

## 功能清单

### 1. 电子书阅读
- 128×32 OLED 横屏显示，每屏 2 行 × 8 个中文字
- 支持 UTF-8 中文 (文泉驿 16px 字体)
- 旋转编码器翻页，带加速滚动
- 章节选择跳转

### 2. 菜单导航
- **继续阅读** — 直接进入上次阅读位置
- **图书列表** — 预装 7 本 + WiFi 上传的书
- **设置** — 查看 WiFi / 字体信息
- **开启 WiFi 上传** — 启动无线传书服务
- 编码器旋转 = 移动光标，按下 = 确认，返回键 = 返回

### 3. WiFi 无线传书
- ESP32 开启 AP 热点: **SSID** `ESP32-eReader` (无密码)
- 手机 / 电脑连接热点后访问 `http://192.168.4.1`
- 网页功能:
  - 📤 上传 .txt 文件到 ESP32
  - 📁 查看已上传文件列表及大小
  - 🗑 删除文件 (POST 表单提交)
  - 📊 实时显示 Flash 剩余空间
  - 🎨 暗色主题，移动端适配
- 上传后文件自动出现在"图书列表"中
- 支持中文文件名、任意 UTF-8 编码文本

### 4. PC 端串口遥控
- Python tkinter 图形界面 (`controller.py`)
- 串口连接 ESP32 (自动检测 COM 口)
- 鼠标点击或键盘快捷键操控:
  - ▲ / W / ↑ — 上翻
  - ▼ / S / ↓ — 下翻
  - 确认 / 空格 / Enter — 确认
  - ◀ / B / ← — 返回
  - ⏻ / P — 开关机
- 操作日志实时显示

### 5. 电源管理
- 长按返回键 (1.5s) 开关机
- 关机时 OLED 显示"已关机"后进入休眠
- 关机状态下长按返回键唤醒

---

## 项目文件

```
esp32-test/
├── platformio.ini           # PlatformIO 项目配置
├── partitions_custom.csv    # 自定义 4MB 分区表
├── controller.py            # PC 端串口遥控器
├── 项目书.md                # 本文档
└── src/
    └── main.cpp             # ESP32 固件主程序 (~675 行)
```

| 文件 | 行数 | 说明 |
|------|------|------|
| `src/main.cpp` | 675 | 全部固件逻辑 (单文件) |
| `controller.py` | 260 | PC 遥控 GUI |
| `platformio.ini` | 12 | 构建配置 |
| `partitions_custom.csv` | 5 | Flash 分区定义 |

---

## 构建与烧录

### 前提条件
- 安装 [PlatformIO IDE](https://platformio.org/) (VS Code 插件) 或 PlatformIO Core
- ESP32-C3 通过 USB 连接电脑
- 安装 CH343 或 CP210x 串口驱动

### 编译烧录
```bash
cd esp32-test
pio run --target upload
```

### 串口监控 (查看运行日志)
```bash
pio device monitor --baud 115200
```

### PC 遥控器启动
```bash
pip install pyserial
python controller.py
```

---

## 串口控制协议

用于 PC 端 `controller.py` 或其他自定义控制器：

| 字符 | 功能 |
|------|------|
| `w` | 向上滚动 / 光标上移 |
| `s` | 向下滚动 / 光标下移 |
| `空格` `\r` `\n` | 确认 |
| `b` | 返回 |
| `p` | 开关机 (模拟长按) |

波特率: 115200, 8-N-1

---

## 资源占用

| 项目 | 使用量 | 总量 | 占比 |
|------|--------|------|------|
| Flash | 1,141 KB | 1,536 KB (app0) | 74.3% |
| RAM | 42.5 KB | 320 KB | 13.3% |
| LittleFS | 可变 | 2,496 KB | — |

---

## 已知限制与改进方向

- **当前限制**:
  - 网页上传只支持 `.txt` 文件
  - WiFi 为开放网络 (无加密)，适合个人使用
  - 文件名不得含英文单引号 (`'`)，已做 HTML 转义处理
  - 上传文件大小受 LittleFS 剩余空间限制 (约 2.4MB)

- **可改进方向**:
  - 添加 WPA2 密码保护
  - 支持更多文件格式 (EPUB 解析等)
  - 阅读进度自动保存
  - 字体大小切换
  - 电池供电 + 电量显示
  - OTA 固件升级
