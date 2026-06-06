# 📚 ESP32 电子书阅读器

基于 **ESP32-C3** 的便携式电子书阅读器，搭载 128×32 OLED 显示屏，支持旋转编码器翻页、WiFi 无线传书、PC 端串口遥控。

![ESP32-C3](https://img.shields.io/badge/MCU-ESP32--C3-blue) ![PlatformIO](https://img.shields.io/badge/build-PlatformIO-orange) ![Arduino](https://img.shields.io/badge/framework-Arduino-00979D) ![License](https://img.shields.io/badge/license-MIT-green)

## 🎯 功能

- 📖 **电子书阅读** — 128×32 OLED 横屏，每屏 2 行 × 8 个中文字，支持 UTF-8
- 📋 **菜单导航** — 旋转编码器操作，4 项主菜单（继续阅读 / 图书列表 / 设置 / WiFi 上传）
- 📡 **WiFi 无线传书** — ESP32 开启 AP 热点，手机/电脑连上即可通过浏览器上传/删除 `.txt` 文件
- 💻 **PC 串口遥控** — Python tkinter 图形界面，鼠标或键盘远程操控
- 📚 **预装书籍** — 内置 7 本经典小说 + 章节浏览
- 🔋 **电源管理** — 长按返回键开关机，休眠省电

## 🔧 硬件

| 组件 | 型号 | 用途 |
|------|------|------|
| 主控 | ESP32-C3-DevKitM-1 | 核心处理 |
| 屏幕 | SSD1306 128×32 OLED (I2C) | 显示 |
| 旋转编码器 | KY-040 | 翻页 + 确认 |
| 按钮 | 轻触开关 | 返回 / 开关机 |

### 引脚连接

| ESP32-C3 | 连接 | 功能 |
|----------|------|------|
| GPIO 8 | OLED SCL | I2C 时钟 |
| GPIO 9 | OLED SDA | I2C 数据 |
| GPIO 2 | 编码器 CLK | 旋转 A |
| GPIO 3 | 编码器 DT | 旋转 B |
| GPIO 10 | 编码器 SW | 确认 |
| GPIO 4 | 按钮 | 返回 / 长按开关机 |

## 📦 依赖

| 库 | 版本 | 用途 |
|----|------|------|
| [U8g2](https://github.com/olikraus/u8g2) | ≥2.34.22 | OLED 显示（含文泉驿中文字体） |
| [OneButton](https://github.com/mathertel/OneButton) | ≥2.6.1 | 按键消抖 / 长按检测 |

## 🚀 构建与烧录

### 前提

- [PlatformIO IDE](https://platformio.org/) (VS Code 插件) 或 PlatformIO Core
- ESP32-C3 通过 USB 连接电脑
- CH343 / CP210x 串口驱动

### 编译烧录

```bash
git clone https://github.com/l3142270073-lab/esp32-c3-classic.git
cd esp32-c3-classic
pio run --target upload
```

### 串口监控

```bash
pio device monitor --baud 115200
```

### PC 遥控器

```bash
pip install pyserial
python controller.py
```

## 🕹️ 串口控制协议

可用于自定义控制器开发：

| 字符 | 功能 |
|------|------|
| `w` | 上滚 / 光标上移 |
| `s` | 下滚 / 光标下移 |
| `空格` `\r` `\n` | 确认 |
| `b` | 返回 |
| `p` | 开关机 (模拟长按) |

波特率: `115200`, 8-N-1

## 📡 WiFi 传书

1. 在菜单选择「开启 WiFi 上传」，ESP32 创建热点 **`ESP32-eReader`**（无密码）
2. 手机/电脑连接该热点
3. 浏览器访问 `http://192.168.4.1`
4. 上传、查看、删除 `.txt` 文件
5. 上传后文件自动出现在设备「图书列表」中

## 📂 项目结构

```
esp32-c3-classic/
├── platformio.ini           # PlatformIO 配置
├── partitions_custom.csv    # 4MB Flash 分区表
├── controller.py            # PC 串口遥控器
├── src/
│   └── main.cpp             # 固件主程序
├── PLAN.md                  # 详细设计文档
└── README.md
```

## ⚠️ 已知限制

- 仅支持 `.txt` 格式上传
- WiFi 为开放网络（适合个人使用）
- 上传文件大小受 LittleFS 剩余空间限制（约 2.4MB）

## 📝 License

MIT
