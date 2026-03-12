# SparkLamp PRO - ESP32 智能台灯机器人

<div align="center">

![SparkLamp](https://img.shields.io/badge/SparkLamp-PRO-blue)
![ESP32](https://img.shields.io/badge/ESP32-C3-green)
![Python](https://img.shields.io/badge/Python-3.13-yellow)
![License](https://img.shields.io/badge/License-MIT-red)

一个基于 ESP32-C3 的智能表情台灯机器人，支持 MQTT 远程控制、语音交互和丰富的动作表情。

[功能特性](#功能特性) • [硬件要求](#硬件要求) • [快速开始](#快速开始) • [使用指南](#使用指南) • [开发文档](#开发文档)

</div>

---

## 📋 目录

- [功能特性](#功能特性)
- [硬件要求](#硬件要求)
- [软件架构](#软件架构)
- [快速开始](#快速开始)
- [使用指南](#使用指南)
- [动作列表](#动作列表)
- [开发文档](#开发文档)
- [故障排除](#故障排除)
- [贡献指南](#贡献指南)
- [许可证](#许可证)

---

## ✨ 功能特性

### 硬件控制
- 🤖 **4轴舵机控制**：肩部旋转/抬升、肘部弯曲、腕部弯曲
- 💡 **LED 灯光控制**：可编程 LED 灯效
- 🔧 **交互式校准**：简单易用的舵机校准系统
- 📡 **多串口通信**：USB 调试 + 舵机控制 + 上位机通信

### 网络功能
- 📶 **WiFi 配置**：WiFiManager 自动配置门户
- 🌐 **MQTT 控制**：通过 MQTT 协议远程控制
- 🔄 **OTA 更新**：无线固件更新
- 🗂️ **LittleFS 文件系统**：动作数据存储

### AI 语音交互
- 🎤 **实时语音对话**：基于 Google Gemini 2.5 Flash 模型
- 🧠 **智能助手**：学习辅导、语言练习、健康提醒
- 🎭 **表情同步**：根据对话内容自动做出相应动作
- 🔊 **音量控制**：语音控制系统音量

### 动作系统
- 📝 **动作录制**：实时录制舵机动作序列
- ▶️ **动作播放**：从 CSV 文件加载并播放动作
- 🎬 **预设动作**：11+ 种预设表情动作
- ⚡ **可调速度**：动作播放速度可调

---

## 🔧 硬件要求

### 必需组件
- **主控板**：ESP32-C3 Super Mini
- **舵机**：4x SMS/STS 系列串行总线舵机
  - ID 1: shoulder_pan (肩部旋转)
  - ID 2: shoulder_lift (肩部抬升)
  - ID 3: elbow_flex (肘部弯曲)
  - ID 4: wrist_flex (腕部弯曲)
- **LED**：可编程 LED 灯带/模块
- **电源**：5V/2A 以上电源适配器

### 引脚连接

| 功能 | GPIO | 说明 |
|------|------|------|
| 舵机 RX | 8 | 连接舵机模块 TX |
| 舵机 TX | 7 | 连接舵机模块 RX |
| 上位机 RX | 2 | 连接上位机 TX |
| 上位机 TX | 3 | 连接上位机 RX |
| LED | 6 | LED 控制引脚 |

---

## 🏗️ 软件架构

```
SparkLamp-PRO-ESP32/
├── SparkLamp-PRO-ESP32.ino    # ESP32 下位机固件
├── agent.py                    # Python AI 语音代理
├── pyproject.toml              # Python 依赖配置
├── CALIBRATION_GUIDE.md        # 舵机校准指南
├── data/                       # 动作数据文件（上传到 ESP32）
│   ├── wake_up_lelamp.csv
│   ├── nod_lelamp.csv
│   ├── headshake_lelamp.csv
│   ├── happy_wiggle_lelamp.csv
│   ├── curious_lelamp.csv
│   ├── scanning_lelamp.csv
│   ├── sad_lelamp.csv
│   ├── shy_lelamp.csv
│   ├── shock_lelamp.csv
│   ├── idle_lelamp.csv
│   └── excited_lelamp.csv
└── recordings/                 # 录制的动作备份
```

---

## 🚀 快速开始

### 1. 硬件组装

1. 按照引脚连接表连接所有组件
2. 确保舵机 ID 正确设置（1-4）
3. 连接电源并测试

### 2. 固件上传

#### 安装 Arduino IDE 和依赖库

```bash
# 安装以下库：
- WiFiManager
- PubSubClient
- SCServo
- LittleFS
```

#### 上传固件

1. 打开 `SparkLamp-PRO-ESP32.ino`
2. 选择开发板：`ESP32C3 Dev Module`
3. 配置参数：
   - Upload Speed: 921600
   - Flash Size: 4MB
   - Partition Scheme: Default
4. 点击上传

#### 上传动作数据

1. 安装 [ESP32 LittleFS 上传插件](https://github.com/lorol/arduino-esp32littlefs-plugin)
2. 将 CSV 文件放在 `data/` 文件夹
3. 工具 -> ESP32 Sketch Data Upload

### 3. WiFi 配置

首次启动时，ESP32 会创建一个 WiFi 热点：
- SSID: `SparkLamp-Setup`
- 连接后自动打开配置页面
- 输入你的 WiFi 信息并保存

### 4. 舵机校准

打开串口监视器（115200 波特率），输入：

```
calibrate
```

按照提示完成交互式校准，详见 [CALIBRATION_GUIDE.md](CALIBRATION_GUIDE.md)

### 5. 测试动作

```
wake_up      # 唤醒动作
nod          # 点头
dance        # 跳舞
```

---

## 📖 使用指南

### 串口命令

#### 动作控制

| 命令 | 说明 | 别名 |
|------|------|------|
| `wake_up` | 唤醒/打招呼 | `hello` |
| `nod` | 点头/同意 | `yes` |
| `headshake` | 摇头/拒绝 | `refuse` |
| `dance` | 跳舞/兴奋 | `happy_wiggle`, `excited` |
| `curious` | 好奇/思考 | `think` |
| `scanning` | 扫描/搜索 | `search` |
| `sad` | 悲伤/鞠躬 | `bow` |
| `shy` | 害羞 | - |
| `shock` | 惊讶/停止 | `stop` |
| `idle` | 放松/待机 | `release` |
| `home` | 归位 | - |

#### 灯光控制

```
on           # 开灯
off          # 关灯
```

#### 录制功能

```
record <filename>    # 开始录制（例：record my_action）
stop                 # 停止录制并保存
play <filename>      # 播放录制的动作
```

#### 校准命令

```
calibrate            # 开始交互式校准
homeall              # 所有舵机归位
info                 # 显示舵机参数
help                 # 显示帮助信息
```

### MQTT 控制

#### 连接信息

- **Broker**: `broker.emqx.io`
- **Port**: `1883`
- **Topic**: `SparkLamp-PRO01`
- **Client ID**: `SparkLamp-PRO01`

#### 发送命令

使用任何 MQTT 客户端发送命令到主题 `SparkLamp-PRO01`：

```bash
# 使用 mosquitto_pub
mosquitto_pub -h broker.emqx.io -t SparkLamp-PRO01 -m "nod"
mosquitto_pub -h broker.emqx.io -t SparkLamp-PRO01 -m "dance"
```

### AI 语音代理

#### 安装依赖

```bash
# 使用 uv（推荐）
uv sync

# 或使用 pip
pip install -r requirements.txt
```

#### 配置环境变量

创建 `.env.local` 文件：

```env
LIVEKIT_URL=wss://your-livekit-server.com
LIVEKIT_API_KEY=your-api-key
LIVEKIT_API_SECRET=your-api-secret
GOOGLE_API_KEY=your-google-api-key
MQTT_TOPIC=SparkLamp-PRO01
```

#### 启动代理

```bash
python agent.py dev

# 或指定自定义 MQTT 主题
python agent.py dev --topic SparkLamp-PRO02
```

#### 语音交互功能

- 🎓 **学习辅导**：苏格拉底式教学，引导式提问
- 🗣️ **语言练习**：口语对话，发音纠正
- 💪 **健康提醒**：监测学习时长，提醒休息
- 🎭 **表情同步**：根据对话内容自动做出相应动作

---

## 🎭 动作列表

| 动作名称 | 文件名 | 情感表达 | 使用场景 |
|---------|--------|---------|---------|
| Wake Up | `wake_up_lelamp.csv` | 精力充沛 | 打招呼、开始任务 |
| Nod | `nod_lelamp.csv` | 同意、理解 | 确认、鼓励 |
| Headshake | `headshake_lelamp.csv` | 否定、纠正 | 拒绝、纠错 |
| Happy Wiggle | `happy_wiggle_lelamp.csv` | 快乐、兴奋 | 庆祝、玩耍 |
| Curious | `curious_lelamp.csv` | 好奇、思考 | 提问、困惑 |
| Scanning | `scanning_lelamp.csv` | 搜索、分析 | 查找信息 |
| Sad | `sad_lelamp.csv` | 悲伤、道歉 | 同情、认错 |
| Shy | `shy_lelamp.csv` | 害羞、可爱 | 接受赞美 |
| Shock | `shock_lelamp.csv` | 惊讶、震惊 | 意外消息 |
| Idle | `idle_lelamp.csv` | 放松、等待 | 待机状态 |
| Excited | `excited_lelamp.csv` | 激动、热情 | 高兴时刻 |

---

## 🛠️ 开发文档

### 添加新动作

1. **录制动作**：
   ```
   record my_new_action
   # 手动移动舵机到各个位置
   stop
   ```

2. **下载文件**：从 ESP32 的 LittleFS 下载 CSV 文件

3. **编辑动作**：使用 Python 或 Excel 编辑 CSV 文件

4. **上传回 ESP32**：放入 `data/` 文件夹并重新上传

### CSV 文件格式

```csv
timestamp,base_yaw.pos,base_pitch.pos,elbow_pitch.pos,wrist_pitch.pos
1000.000,-15.234,23.456,-8.901,12.345
1000.050,-14.123,24.567,-7.890,13.456
...
```

- **timestamp**: 时间戳（秒）
- **base_yaw.pos**: 肩部旋转角度（-90° ~ +90°）
- **base_pitch.pos**: 肩部抬升角度（-90° ~ +90°）
- **elbow_pitch.pos**: 肘部弯曲角度（-90° ~ +90°）
- **wrist_pitch.pos**: 腕部弯曲角度（-90° ~ +90°）

### 修改 MQTT 配置

在 `SparkLamp-PRO-ESP32.ino` 中修改：

```cpp
const char *mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;
const char *mqtt_topic = "SparkLamp-PRO01";  // 修改主题
const char *mqtt_client_id = "SparkLamp-PRO01";  // 修改客户端ID
```

### OTA 更新

1. 确保 ESP32 和电脑在同一网络
2. Arduino IDE -> 工具 -> 端口 -> 选择网络端口
3. 上传新固件

OTA 密码：`sparklamp2025`

---

## 🐛 故障排除

### 舵机不动

1. 检查舵机电源是否充足（5V/2A+）
2. 检查串口连接是否正确
3. 使用 `readall` 命令检查舵机通信
4. 检查舵机 ID 是否正确设置

### WiFi 连接失败

1. 重启 ESP32，连接到 `SparkLamp-Setup` 热点
2. 重新配置 WiFi 信息
3. 检查路由器是否支持 2.4GHz WiFi

### MQTT 连接失败

1. 检查网络连接
2. 尝试使用其他 MQTT broker
3. 检查防火墙设置

### 动作播放异常

1. 运行舵机校准：`calibrate`
2. 检查 CSV 文件格式是否正确
3. 检查角度范围是否在 -90° ~ +90° 之间

### AI 代理无法启动

1. 检查 `.env.local` 配置是否正确
2. 确认 LiveKit 服务器可访问
3. 检查 Google API Key 是否有效
4. 查看日志输出排查错误

---

## 🤝 贡献指南

欢迎贡献代码、报告问题或提出建议！

1. Fork 本仓库
2. 创建特性分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 开启 Pull Request

---

## 📄 许可证

本项目采用 MIT 许可证 - 详见 [LICENSE](LICENSE) 文件

---

## 👥 作者

**Spark Lab**
- 创始人：Dicson Pan
- 邮箱：sparkmindsacademy@gmail.com

---

## 🙏 致谢

- [ESP32 Arduino Core](https://github.com/espressif/arduino-esp32)
- [WiFiManager](https://github.com/tzapu/WiFiManager)
- [PubSubClient](https://github.com/knolleary/pubsubclient)
- [LiveKit](https://livekit.io/)
- [Google Gemini](https://deepmind.google/technologies/gemini/)

---

<div align="center">

**⭐ 如果这个项目对你有帮助，请给个 Star！⭐**

Made with ❤️ by Spark Lab

</div>
