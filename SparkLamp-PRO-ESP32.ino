/*
 * SparkLamp-PRO ESP32C3 Super Mini 下位机 (LittleFS版本)
 * 功能：接收MQTT/串口指令，控制舵机执行动作
 * 支持：WiFiManager配置、OTA更新、LittleFS文件系统
 *
 * 串口分配：
 * - Serial (USB): 调试输出
 * - Serial1 (GPIO 8/7): 舵机控制 (1000000 baud)
 * - HostSerial (GPIO 2/3): 上位机通信 (9600 baud)
 *
 * 动作文件：从LittleFS读取CSV文件
 * 上传CSV文件：工具 -> ESP32 Sketch Data Upload
 */

#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <PubSubClient.h>
#include <SCServo.h>
#include <WiFi.h>
#include <WiFiManager.h>

// ===== 舵机配置 =====
SMS_STS st;

// 舵机硬件串口引脚定义（Serial1控制舵机）
#define SERVO_RXD 8 // 舵机串口RX（接舵机模块TX）
#define SERVO_TXD 7 // 舵机串口TX（接舵机模块RX）

// 上位机串口引脚定义 (UART0)
#define HOST_RXD 2 // 上位机串口RX（接上位机TX）
#define HOST_TXD 3 // 上位机串口TX（接上位机RX）

// 串口实例
HardwareSerial HostSerial(0);

// LED引脚
#define LED_PIN 6

// 舵机参数结构
typedef struct {
  uint8_t id;
  int16_t homing;
  int16_t min_pos;
  int16_t max_pos;
} ServoParam;

// 舵机列表：shoulder_pan(1)/shoulder_lift(2)/elbow_flex(3)/wrist_flex(4)
// ServoParam servo_list[4] = {{1, 2048, 613, 3330},
//                            {2, 2092, 2542, 1503},
//                            {3, 2242, 1286, 2708},
//                            {4, 2032, 1514, 3146}};
ServoParam servo_list[4] = {
    {1, 2034, 646, 3397},  // shoulder_pan (肩部旋转)
    {2, 2032, 2544, 1479}, // shoulder_lift (肩部抬升)
    {3, 1608, 1283, 2721}, // elbow_flex (肘部弯曲)
    {4, 2065, 1515, 3158}  // wrist_flex (腕部弯曲)
};
// ===== MQTT配置 =====
const char *mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;
const char *mqtt_topic = "SparkLamp-PRO01";
const char *mqtt_client_id = "SparkLamp-PRO01";

WiFiClient espClient;
PubSubClient mqtt_client(espClient);

// ===== 全局变量 =====
bool is_playing = false;
bool lampState = false;
unsigned long last_reconnect_attempt = 0;
bool is_recording = false;
String recording_filename = "";
unsigned long last_record_time = 0;
String serialBuffer = "";
String hostSerialBuffer = "";
// 动作数据结构
struct MotionFrame {
  float base_yaw;
  float base_pitch;
  float elbow_pitch;
  float wrist_pitch;
};

#define MAX_FRAMES 500
MotionFrame motionBuffer[MAX_FRAMES];
int currentFrameCount = 0;

// 校准模式状态
enum CalibrationState {
  CAL_IDLE,        // 未在校准
  CAL_SERVO1_MIN,  // 舵机1最小位置
  CAL_SERVO1_MAX,  // 舵机1最大位置
  CAL_SERVO1_HOME, // 舵机1中位
  CAL_SERVO2_MIN,  // 舵机2最小位置
  CAL_SERVO2_MAX,  // 舵机2最大位置
  CAL_SERVO2_HOME, // 舵机2中位
  CAL_SERVO3_MIN,  // 舵机3最小位置
  CAL_SERVO3_MAX,  // 舵机3最大位置
  CAL_SERVO3_HOME, // 舵机3中位
  CAL_SERVO4_MIN,  // 舵机4最小位置
  CAL_SERVO4_MAX,  // 舵机4最大位置
  CAL_SERVO4_HOME, // 舵机4中位
  CAL_COMPLETE     // 校准完成
};

CalibrationState calState = CAL_IDLE;

// 临时存储校准数据
struct CalibrationData {
  int16_t min_pos;
  int16_t max_pos;
  int16_t homing;
} calData[4];

// ===== 函数声明 =====
void setupWiFi();
void setupOTA();
void setupMQTT();
void setupLittleFS();
void reconnectMQTT();
void executeAction(String action);
bool loadMotionFromFile(const char *filename);
void playLoadedMotion(int speed_ms);
void writeServoSafe(uint8_t servo_id, int16_t target_pos, uint16_t speed = 1500,
                    uint8_t acc = 50);
int mapAngleToPosition(float angle, ServoParam servo);
float mapPositionToAngle(int position, ServoParam servo);
void saveRecordingToFile();
void moveToHome();
void serialCommandHandler();
void hostSerialCommandHandler();

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n=== SparkLamp ESP32C3 启动 (LittleFS版) ===");
  Serial.println("串口分配:");
  Serial.println("  - Serial (USB): 调试输出 (115200 baud)");
  Serial.println("  - Serial1 (GPIO 8/7): 舵机控制 (1000000 baud)");
  Serial.println("  - HostSerial (GPIO 2/3): 上位机通信 (9600 baud)");

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // 初始化LittleFS
  setupLittleFS();

  // 初始化舵机串口
  Serial1.begin(1000000, SERIAL_8N1, SERVO_RXD, SERVO_TXD);
  st.pSerial = &Serial1;
  delay(500);
  Serial.println("舵机串口已初始化");

  // 初始化上位机串口
  HostSerial.begin(9600, SERIAL_8N1, HOST_RXD, HOST_TXD);
  Serial.println("上位机串口已初始化");

  // WiFi配置
  setupWiFi();

  // OTA配置
  setupOTA();

  // MQTT配置
  setupMQTT();

  // 舵机归位
  Serial.println("舵机归位中...");
  // moveToHome();
  executeAction("wake_up");
  digitalWrite(LED_PIN, HIGH);
  Serial.println("=== 系统就绪 ===");
  Serial.println("输入 'calibrate' 开始交互式校准");
  Serial.println("输入 'help' 查看所有命令\n");
}

void loop() {
  ArduinoOTA.handle();

  if (!mqtt_client.connected()) {
    unsigned long now = millis();
    if (now - last_reconnect_attempt > 5000) {
      last_reconnect_attempt = now;
      reconnectMQTT();
    }
  } else {
    mqtt_client.loop();
  }

  serialCommandHandler();
  hostSerialCommandHandler();

  // ===== 录制循环 =====
  if (is_recording) {
    unsigned long now = millis();
    if (now - last_record_time >= 50) { // 20Hz采样 (50ms间隔)
      last_record_time = now;

      if (currentFrameCount < MAX_FRAMES) {
        // 读取所有舵机位置并转换为角度
        int pos1 = st.ReadPos(1);
        int pos2 = st.ReadPos(2);
        int pos3 = st.ReadPos(3);
        int pos4 = st.ReadPos(4);

        motionBuffer[currentFrameCount].base_yaw =
            mapPositionToAngle(pos1, servo_list[0]);
        motionBuffer[currentFrameCount].base_pitch =
            mapPositionToAngle(pos2, servo_list[1]);
        motionBuffer[currentFrameCount].elbow_pitch =
            mapPositionToAngle(pos3, servo_list[2]);
        motionBuffer[currentFrameCount].wrist_pitch =
            mapPositionToAngle(pos4, servo_list[3]);

        currentFrameCount++;
        if (currentFrameCount % 10 == 0) {
          Serial.printf("录制中... %d/%d\r", currentFrameCount, MAX_FRAMES);
        }
      } else {
        Serial.println("\n缓冲区已满，自动停止录制");
        executeAction("stop");
      }
    }
  }

  delay(10);
}

// ===== WiFi配置 =====
void setupWiFi() {
  WiFiManager wm;
  wm.setConfigPortalTimeout(180);

  Serial.println("连接WiFi...");
  if (!wm.autoConnect("SparkLamp-Setup")) {
    Serial.println("WiFi连接失败，重启...");
    delay(3000);
    ESP.restart();
  }

  Serial.println("WiFi已连接!");
  Serial.print("IP地址: ");
  Serial.println(WiFi.localIP());
}

// ===== OTA配置 =====
void setupOTA() {
  ArduinoOTA.setHostname("SparkLamp-PRO-001");
  ArduinoOTA.setPassword("sparklamp2025");

  ArduinoOTA.onStart([]() {
    String type =
        (ArduinoOTA.getCommand() == U_FLASH) ? "sketch" : "filesystem";
    Serial.println("开始OTA更新: " + type);
    digitalWrite(LED_PIN, HIGH);
  });

  ArduinoOTA.onEnd([]() {
    Serial.println("\nOTA更新完成");
    digitalWrite(LED_PIN, LOW);
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("进度: %u%%\r", (progress / (total / 100)));
    digitalWrite(LED_PIN, (millis() / 200) % 2);
  });

  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("错误[%u]: ", error);
    if (error == OTA_AUTH_ERROR)
      Serial.println("认证失败");
    else if (error == OTA_BEGIN_ERROR)
      Serial.println("开始失败");
    else if (error == OTA_CONNECT_ERROR)
      Serial.println("连接失败");
    else if (error == OTA_RECEIVE_ERROR)
      Serial.println("接收失败");
    else if (error == OTA_END_ERROR)
      Serial.println("结束失败");
  });

  ArduinoOTA.begin();
  Serial.println("OTA已启用");
}

// ===== LittleFS配置 =====
void setupLittleFS() {
  Serial.println("初始化LittleFS...");
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS挂载失败！");
    return;
  }

  Serial.println("LittleFS已挂载");

  // 列出所有文件
  File root = LittleFS.open("/");
  File file = root.openNextFile();
  Serial.println("文件列表:");
  while (file) {
    Serial.print("  - ");
    Serial.print(file.name());
    Serial.print(" (");
    Serial.print(file.size());
    Serial.println(" bytes)");
    file = root.openNextFile();
  }
}

// ===== MQTT配置 =====
void setupMQTT() {
  mqtt_client.setServer(mqtt_server, mqtt_port);
  mqtt_client.setCallback([](char *topic, byte *payload, unsigned int length) {
    String message = "";
    for (unsigned int i = 0; i < length; i++) {
      message += (char)payload[i];
    }
    Serial.println("MQTT收到: " + message);
    executeAction(message);
  });
}

void reconnectMQTT() {
  if (mqtt_client.connect(mqtt_client_id)) {
    Serial.println("MQTT已连接");
    mqtt_client.subscribe(mqtt_topic);
    Serial.println("订阅主题: " + String(mqtt_topic));
  }
}

// ===== 从LittleFS加载动作文件 =====
bool loadMotionFromFile(const char *filename) {
  String filepath = String("/") + filename;

  if (!LittleFS.exists(filepath)) {
    Serial.println("文件不存在: " + filepath);
    return false;
  }

  File file = LittleFS.open(filepath, "r");
  if (!file) {
    Serial.println("无法打开文件: " + filepath);
    return false;
  }

  Serial.println("加载动作文件: " + filepath);

  // 跳过CSV头部
  String header = file.readStringUntil('\n');

  // 读取数据行
  currentFrameCount = 0;
  while (file.available() && currentFrameCount < MAX_FRAMES) {
    String line = file.readStringUntil('\n');
    line.trim();

    if (line.length() == 0)
      continue;

    // 解析CSV行:
    // timestamp,base_yaw.pos,base_pitch.pos,elbow_pitch.pos,wrist_pitch.pos
    int idx1 = line.indexOf(',');
    int idx2 = line.indexOf(',', idx1 + 1);
    int idx3 = line.indexOf(',', idx2 + 1);
    int idx4 = line.indexOf(',', idx3 + 1);

    if (idx1 > 0 && idx2 > 0 && idx3 > 0 && idx4 > 0) {
      motionBuffer[currentFrameCount].base_yaw =
          line.substring(idx1 + 1, idx2).toFloat();
      motionBuffer[currentFrameCount].base_pitch =
          line.substring(idx2 + 1, idx3).toFloat();
      motionBuffer[currentFrameCount].elbow_pitch =
          line.substring(idx3 + 1, idx4).toFloat();
      motionBuffer[currentFrameCount].wrist_pitch =
          line.substring(idx4 + 1).toFloat();

      currentFrameCount++;
    }
  }

  file.close();

  Serial.printf("加载完成，共 %d 帧\n", currentFrameCount);
  return currentFrameCount > 0;
}

// ===== 舵机安全控制函数 =====
// ===== 舵机安全控制函数 =====
void writeServoSafe(uint8_t servo_id, int16_t target_pos, uint16_t speed,
                    uint8_t acc) {
  for (int i = 0; i < 4; i++) {
    if (servo_list[i].id == servo_id) {
      // Fix for inverted range (min > max)
      int16_t true_min = min(servo_list[i].min_pos, servo_list[i].max_pos);
      int16_t true_max = max(servo_list[i].min_pos, servo_list[i].max_pos);

      int16_t safe_pos = constrain(target_pos, true_min, true_max);
      st.WritePosEx(servo_id, safe_pos, speed, acc);
      return;
    }
  }
}

// ===== 播放已加载的动作 =====
void playLoadedMotion(int speed_ms) {
  if (currentFrameCount == 0) {
    Serial.println("没有加载的动作数据");
    return;
  }

  is_playing = true;
  Serial.println("开始播放动作，帧数: " + String(currentFrameCount));

  uint16_t servo_speed = map(speed_ms, 10, 100, 1500, 300);
  servo_speed = constrain(servo_speed, 300, 2000);

  for (int i = 0; i < currentFrameCount; i++) {
    int pos1 = mapAngleToPosition(motionBuffer[i].base_yaw, servo_list[0]);
    int pos2 = mapAngleToPosition(motionBuffer[i].base_pitch, servo_list[1]);
    int pos3 = mapAngleToPosition(motionBuffer[i].elbow_pitch, servo_list[2]);
    int pos4 = mapAngleToPosition(motionBuffer[i].wrist_pitch, servo_list[3]);

    writeServoSafe(1, pos1, servo_speed, 50);
    writeServoSafe(2, pos2, servo_speed, 50);
    writeServoSafe(3, pos3, servo_speed, 50);
    writeServoSafe(4, pos4, servo_speed, 50);

    delay(max(50, speed_ms / 2));
  }

  is_playing = false;
  Serial.println("动作播放完成");
}

// ===== USB串口命令处理 =====
void serialCommandHandler() {
  while (Serial.available() > 0) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      if (serialBuffer.length() > 0) {
        serialBuffer.trim();
        Serial.println("[USB] 收到指令: " + serialBuffer);
        executeAction(serialBuffer);
        serialBuffer = "";
      }
    } else {
      serialBuffer += c;
      if (serialBuffer.length() > 64) {
        Serial.println("警告: USB串口缓冲区溢出");
        serialBuffer = "";
      }
    }
  }
}

// ===== 上位机串口命令处理 =====
void hostSerialCommandHandler() {
  while (HostSerial.available() > 0) {
    char c = HostSerial.read();

    if (c == '\n' || c == '\r') {
      if (hostSerialBuffer.length() > 0) {
        hostSerialBuffer.trim();
        Serial.println("[HOST] 收到指令: " + hostSerialBuffer);
        HostSerial.println("OK:" + hostSerialBuffer);
        executeAction(hostSerialBuffer);
        hostSerialBuffer = "";
      }
    } else {
      hostSerialBuffer += c;
      if (hostSerialBuffer.length() > 64) {
        Serial.println("警告: 上位机串口缓冲区溢出");
        HostSerial.println("ERR:BUFFER_OVERFLOW");
        hostSerialBuffer = "";
      }
    }
  }
}

// ===== 交互式校准模式 =====
void startCalibration() {
  Serial.println(
      "\n╔════════════════════════════════════════════════════════╗");
  Serial.println("║          SparkLamp 舵机交互式校准程序                 ║");
  Serial.println("╚════════════════════════════════════════════════════════╝");
  Serial.println("\n校准流程：");
  Serial.println("1. 程序会依次提示你调整每个舵机");
  Serial.println("2. 手动移动舵机到指定位置（最小/最大/中位）");
  Serial.println("3. 调整好后，发送 'ok' 或 'next' 确认");
  Serial.println("4. 完成所有舵机后，程序会显示校准结果");
  Serial.println("\n注意：请轻柔移动舵机，避免损坏机械结构！\n");

  // 解锁所有舵机，允许手动移动
  Serial.println("正在解锁所有舵机...");
  for (int i = 1; i <= 4; i++) {
    st.EnableTorque(i, 0); // 禁用扭矩，允许手动移动
    delay(50);
  }
  Serial.println("✓ 舵机已解锁，现在可以手动移动\n");

  calState = CAL_SERVO1_MIN;
  processCalibrationStep();
}

void processCalibrationStep() {
  const char *servoNames[] = {"shoulder_pan (肩部旋转)",
                              "shoulder_lift (肩部抬升)",
                              "elbow_flex (肘部弯曲)", "wrist_flex (腕部弯曲)"};

  int servoIndex = -1;
  String instruction = "";

  switch (calState) {
  case CAL_SERVO1_MIN:
    servoIndex = 0;
    instruction = "请手动移动舵机1到【最小位置】（向左/向下转到底）";
    break;
  case CAL_SERVO1_MAX:
    servoIndex = 0;
    instruction = "请手动移动舵机1到【最大位置】（向右/向上转到底）";
    break;
  case CAL_SERVO1_HOME:
    servoIndex = 0;
    instruction = "请手动移动舵机1到【中位位置】（正中间）";
    break;

  case CAL_SERVO2_MIN:
    servoIndex = 1;
    instruction = "请手动移动舵机2到【最小位置】（向左/向下转到底）";
    break;
  case CAL_SERVO2_MAX:
    servoIndex = 1;
    instruction = "请手动移动舵机2到【最大位置】（向右/向上转到底）";
    break;
  case CAL_SERVO2_HOME:
    servoIndex = 1;
    instruction = "请手动移动舵机2到【中位位置】（正中间）";
    break;

  case CAL_SERVO3_MIN:
    servoIndex = 2;
    instruction = "请手动移动舵机3到【最小位置】（向左/向下转到底）";
    break;
  case CAL_SERVO3_MAX:
    servoIndex = 2;
    instruction = "请手动移动舵机3到【最大位置】（向右/向上转到底）";
    break;
  case CAL_SERVO3_HOME:
    servoIndex = 2;
    instruction = "请手动移动舵机3到【中位位置】（正中间）";
    break;

  case CAL_SERVO4_MIN:
    servoIndex = 3;
    instruction = "请手动移动舵机4到【最小位置】（向左/向下转到底）";
    break;
  case CAL_SERVO4_MAX:
    servoIndex = 3;
    instruction = "请手动移动舵机4到【最大位置】（向右/向上转到底）";
    break;
  case CAL_SERVO4_HOME:
    servoIndex = 3;
    instruction = "请手动移动舵机4到【中位位置】（正中间）";
    break;

  case CAL_COMPLETE:
    printCalibrationResults();
    return;

  default:
    return;
  }

  if (servoIndex >= 0) {
    Serial.println("\n────────────────────────────────────────");
    Serial.printf("【步骤 %d/12】舵机 %d - %s\n", (int)calState, servoIndex + 1,
                  servoNames[servoIndex]);
    Serial.println(instruction);
    Serial.println("调整完成后，发送 'ok' 或 'next' 继续");
    Serial.println("────────────────────────────────────────");
  }
}

void recordCalibrationValue() {
  int servoIndex = -1;
  int posType = 0; // 0=min, 1=max, 2=home

  // 确定当前是哪个舵机的哪个位置
  if (calState >= CAL_SERVO1_MIN && calState <= CAL_SERVO1_HOME) {
    servoIndex = 0;
    posType = (int)calState - (int)CAL_SERVO1_MIN;
  } else if (calState >= CAL_SERVO2_MIN && calState <= CAL_SERVO2_HOME) {
    servoIndex = 1;
    posType = (int)calState - (int)CAL_SERVO2_MIN;
  } else if (calState >= CAL_SERVO3_MIN && calState <= CAL_SERVO3_HOME) {
    servoIndex = 2;
    posType = (int)calState - (int)CAL_SERVO3_MIN;
  } else if (calState >= CAL_SERVO4_MIN && calState <= CAL_SERVO4_HOME) {
    servoIndex = 3;
    posType = (int)calState - (int)CAL_SERVO4_MIN;
  }

  if (servoIndex >= 0) {
    // 读取舵机当前位置
    int pos = st.ReadPos(servoIndex + 1);
    delay(50);

    // 存储到对应位置
    if (posType == 0) {
      calData[servoIndex].min_pos = pos;
      Serial.printf("✓ 已记录舵机 %d 最小位置: %d\n", servoIndex + 1, pos);
    } else if (posType == 1) {
      calData[servoIndex].max_pos = pos;
      Serial.printf("✓ 已记录舵机 %d 最大位置: %d\n", servoIndex + 1, pos);
    } else if (posType == 2) {
      calData[servoIndex].homing = pos;
      Serial.printf("✓ 已记录舵机 %d 中位位置: %d\n", servoIndex + 1, pos);
    }

    // 进入下一步
    calState = (CalibrationState)((int)calState + 1);
    delay(500);
    processCalibrationStep();
  }
}

void printCalibrationResults() {
  Serial.println(
      "\n╔════════════════════════════════════════════════════════╗");
  Serial.println("║              校准完成！请复制以下代码                 ║");
  Serial.println(
      "╚════════════════════════════════════════════════════════╝\n");

  // 重新锁定舵机
  Serial.println("正在锁定舵机...");
  for (int i = 1; i <= 4; i++) {
    st.EnableTorque(i, 1); // 启用扭矩
    delay(50);
  }
  Serial.println("✓ 舵机已锁定\n");

  Serial.println("// 将以下代码替换到程序中的 servo_list 定义：");
  Serial.println("\nServoParam servo_list[4] = {");

  const char *comments[] = {
      "  {1, %4d, %4d, %4d},  // shoulder_pan (肩部旋转)\n",
      "  {2, %4d, %4d, %4d},  // shoulder_lift (肩部抬升)\n",
      "  {3, %4d, %4d, %4d},  // elbow_flex (肘部弯曲)\n",
      "  {4, %4d, %4d, %4d}   // wrist_flex (腕部弯曲)\n"};

  for (int i = 0; i < 4; i++) {
    Serial.printf(comments[i], calData[i].homing, calData[i].min_pos,
                  calData[i].max_pos);
  }

  Serial.println("};\n");

  Serial.println("校准数据摘要：");
  Serial.println("ID | 名称           | 中位  | 最小  | 最大  | 范围");
  Serial.println("---|----------------|-------|-------|-------|------");

  const char *names[] = {"shoulder_pan  ", "shoulder_lift ", "elbow_flex    ",
                         "wrist_flex    "};
  for (int i = 0; i < 4; i++) {
    int range = calData[i].max_pos - calData[i].min_pos;
    Serial.printf(" %d | %s | %5d | %5d | %5d | %5d\n", i + 1, names[i],
                  calData[i].homing, calData[i].min_pos, calData[i].max_pos,
                  range);
  }

  Serial.println("\n提示：");
  Serial.println("1. 复制上面的代码到程序中");
  Serial.println("2. 重新上传程序");
  Serial.println("3. 发送 'homeall' 测试归位是否正确");
  Serial.println("4. 发送动作命令测试效果\n");

  calState = CAL_IDLE;
}

// ===== 校准模式命令处理 =====
void handleCalibrationCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();

  // 如果正在校准过程中，处理确认命令
  if (calState != CAL_IDLE && calState != CAL_COMPLETE) {
    if (cmd == "ok" || cmd == "next" || cmd == "y" || cmd == "yes") {
      recordCalibrationValue();
      return;
    } else if (cmd == "cancel" || cmd == "quit") {
      Serial.println("\n校准已取消");
      calState = CAL_IDLE;
      return;
    }
  }

  // 命令格式：
  // calibrate / cal        - 开始交互式校准
  // servo <id> <position>  - 设置舵机位置 (例如: servo 1 2000)
  // angle <id> <angle>     - 设置舵机角度 (例如: angle 2 -30)
  // home <id>              - 单个舵机归位 (例如: home 1)
  // homeall                - 所有舵机归位
  // read <id>              - 读取舵机当前位置
  // readall                - 读取所有舵机位置
  // info                   - 显示舵机参数信息

  if (cmd == "calibrate" || cmd == "cal") {
    startCalibration();

  } else if (cmd == "unlock") {
    // 手动解锁所有舵机
    Serial.println("解锁所有舵机...");
    for (int i = 1; i <= 4; i++) {
      st.EnableTorque(i, 0);
      delay(50);
    }
    Serial.println("✓ 舵机已解锁，可以手动移动");

  } else if (cmd == "lock") {
    // 手动锁定所有舵机
    Serial.println("锁定所有舵机...");
    for (int i = 1; i <= 4; i++) {
      st.EnableTorque(i, 1);
      delay(50);
    }
    Serial.println("✓ 舵机已锁定");

  } else if (cmd.startsWith("servo ")) {
    // servo <id> <position>
    int id = cmd.substring(6, cmd.indexOf(' ', 6)).toInt();
    int pos = cmd.substring(cmd.indexOf(' ', 6) + 1).toInt();

    Serial.printf("设置舵机 %d 到位置 %d\n", id, pos);
    writeServoSafe(id, pos, 800, 50);

  } else if (cmd.startsWith("angle ")) {
    // angle <id> <angle>
    int id = cmd.substring(6, cmd.indexOf(' ', 6)).toInt();
    float angle = cmd.substring(cmd.indexOf(' ', 6) + 1).toFloat();

    // 找到对应舵机
    for (int i = 0; i < 4; i++) {
      if (servo_list[i].id == id) {
        int pos = mapAngleToPosition(angle, servo_list[i]);
        Serial.printf("设置舵机 %d 到角度 %.2f° (位置 %d)\n", id, angle, pos);
        writeServoSafe(id, pos, 800, 50);
        break;
      }
    }

  } else if (cmd.startsWith("home ")) {
    // home <id>
    int id = cmd.substring(5).toInt();
    for (int i = 0; i < 4; i++) {
      if (servo_list[i].id == id) {
        Serial.printf("舵机 %d 归位到 %d\n", id, servo_list[i].homing);
        writeServoSafe(id, servo_list[i].homing, 800, 50);
        break;
      }
    }

  } else if (cmd == "homeall") {
    moveToHome();

  } else if (cmd.startsWith("read ")) {
    // read <id>
    int id = cmd.substring(5).toInt();
    int pos = st.ReadPos(id);
    Serial.printf("舵机 %d 当前位置: %d\n", id, pos);

  } else if (cmd == "readall") {
    Serial.println("=== 读取所有舵机位置 ===");
    for (int i = 0; i < 4; i++) {
      int pos = st.ReadPos(servo_list[i].id);
      Serial.printf("  舵机 %d: %d\n", servo_list[i].id, pos);
      delay(50);
    }

  } else if (cmd == "info") {
    Serial.println("\n=== 舵机参数信息 ===");
    Serial.println("ID | 名称           | 中位  | 最小  | 最大");
    Serial.println("---|----------------|-------|-------|-------");
    Serial.printf(" 1 | shoulder_pan   | %5d | %5d | %5d\n",
                  servo_list[0].homing, servo_list[0].min_pos,
                  servo_list[0].max_pos);
    Serial.printf(" 2 | shoulder_lift  | %5d | %5d | %5d\n",
                  servo_list[1].homing, servo_list[1].min_pos,
                  servo_list[1].max_pos);
    Serial.printf(" 3 | elbow_flex     | %5d | %5d | %5d\n",
                  servo_list[2].homing, servo_list[2].min_pos,
                  servo_list[2].max_pos);
    Serial.printf(" 4 | wrist_flex     | %5d | %5d | %5d\n",
                  servo_list[3].homing, servo_list[3].min_pos,
                  servo_list[3].max_pos);
    Serial.println(
        "\n角度映射公式: position = min + (angle + 90) / 180 * (max - min)");
    Serial.println("角度范围: -90° ~ +90°\n");

  } else if (cmd == "help" || cmd == "?") {
    Serial.println("\n=== 校准模式命令 ===");
    Serial.println("calibrate / cal        - 开始交互式校准（推荐）");
    Serial.println("unlock                 - 解锁舵机（允许手动移动）");
    Serial.println("lock                   - 锁定舵机");
    Serial.println("servo <id> <pos>       - 设置舵机位置 (例: servo 1 2000)");
    Serial.println("angle <id> <angle>     - 设置舵机角度 (例: angle 2 -30)");
    Serial.println("home <id>              - 单个舵机归位 (例: home 1)");
    Serial.println("homeall                - 所有舵机归位");
    Serial.println("read <id>              - 读取舵机位置 (例: read 1)");
    Serial.println("readall                - 读取所有舵机位置");
    Serial.println("info                   - 显示舵机参数");
    Serial.println("help / ?               - 显示此帮助\n");
    Serial.println("=== 动作命令 ===");
    Serial.println("hello/wake_up, nod/yes, headshake/refuse");
    Serial.println("dance/excited, curious/think, sad/bow");
    Serial.println("shock/stop, idle/release, shy, scanning");
    Serial.println("on/off (灯光), home (归位)\n");
  }
}

// ===== 动作执行 =====
void executeAction(String action) {
  if (is_playing) {
    Serial.println("动作执行中，忽略新指令");
    return;
  }

  action.toLowerCase();

  // 检查是否是校准命令
  if (action.startsWith("servo ") || action.startsWith("angle ") ||
      action.startsWith("home ") || action.startsWith("read ") ||
      action == "homeall" || action == "readall" || action == "info" ||
      action == "help" || action == "?" || action == "calibrate" ||
      action == "cal" || action == "unlock" || action == "lock" ||
      action == "ok" || action == "next" || action == "y" || action == "yes" ||
      action == "cancel" || action == "quit") {
    handleCalibrationCommand(action);
    return;
  }

  // 录制命令处理
  if (action.startsWith("record ")) {
    String filename = action.substring(7);
    filename.trim();
    if (filename.length() == 0)
      filename = "new_motion";
    if (!filename.endsWith(".csv"))
      filename += ".csv";

    recording_filename = filename;
    currentFrameCount = 0;
    is_recording = true;
    last_record_time = 0;

    Serial.println("开始录制: " + recording_filename);
    Serial.println("解锁舵机中...");

    // 解锁所有舵机
    for (int i = 1; i <= 4; i++) {
      st.EnableTorque(i, 0);
      delay(20);
    }
    return;

  } else if (action == "stop" || action == "save") {
    if (is_recording) {
      is_recording = false;
      Serial.println("\n停止录制");
      saveRecordingToFile();

      // 重新锁定
      Serial.println("重新锁定舵机...");
      for (int i = 1; i <= 4; i++) {
        st.EnableTorque(i, 1);
        delay(20);
      }
    } else {
      // 停止播放
      is_playing = false;
      Serial.println("停止播放");
    }
    return;
  } else if (action.startsWith("play ")) {
    String filename = action.substring(5);
    filename.trim();
    if (!filename.endsWith(".csv"))
      filename += ".csv";

    if (loadMotionFromFile(filename.c_str())) {
      playLoadedMotion(60);
    }
    return;
  }

  // 动作映射到CSV文件
  if (action == "hello" || action == "wake_up") {
    if (loadMotionFromFile("wake_up_lelamp.csv")) {
      playLoadedMotion(60);
    }
  } else if (action == "yes" || action == "nod") {
    if (loadMotionFromFile("nod_lelamp.csv")) {
      playLoadedMotion(60);
    }
  } else if (action == "refuse" || action == "headshake") {
    if (loadMotionFromFile("headshake_lelamp.csv")) {
      playLoadedMotion(60);
    }
  } else if (action == "dance" || action == "happy_wiggle" ||
             action == "excited") {
    if (loadMotionFromFile("happy_wiggle_lelamp.csv")) {
      playLoadedMotion(50);
    }
  } else if (action == "think" || action == "curious") {
    if (loadMotionFromFile("curious_lelamp.csv")) {
      playLoadedMotion(70);
    }
  } else if (action == "scanning") {
    if (loadMotionFromFile("scanning_lelamp.csv")) {
      playLoadedMotion(70);
    }
  } else if (action == "bow" || action == "sad") {
    if (loadMotionFromFile("sad_lelamp.csv")) {
      playLoadedMotion(80);
    }
  } else if (action == "shy") {
    if (loadMotionFromFile("shy_lelamp.csv")) {
      playLoadedMotion(80);
    }
  } else if (action == "stop" || action == "shock") {
    if (loadMotionFromFile("shock_lelamp.csv")) {
      playLoadedMotion(40);
    }
  } else if (action == "release" || action == "idle") {
    if (loadMotionFromFile("idle_lelamp.csv")) {
      playLoadedMotion(70);
    }
  } else if (action == "home") {
    moveToHome();
  } else if (action == "on") {
    lampState = true;
    Serial.println("已开灯");
  } else if (action == "off") {
    lampState = false;
    Serial.println("已关灯");
  } else {
    Serial.println("未知指令: " + action);
  }
}

// ===== 角度映射到舵机位置 =====
int mapAngleToPosition(float angle, ServoParam servo) {
  float normalized = (angle + 90.0) / 180.0;
  int position =
      servo.min_pos + (int)(normalized * (servo.max_pos - servo.min_pos));

  // 处理反向范围 (min > max) 的情况
  int true_min = min(servo.min_pos, servo.max_pos);
  int true_max = max(servo.min_pos, servo.max_pos);

  return constrain(position, true_min, true_max);
}

float mapPositionToAngle(int position, ServoParam servo) {
  // position = min + norm * (max - min)
  // norm = (position - min) / (max - min)
  if (servo.max_pos == servo.min_pos)
    return 0;

  float normalized = (float)(position - servo.min_pos) /
                     (float)(servo.max_pos - servo.min_pos);
  float angle = (normalized * 180.0) - 90.0;
  return angle;
}

void saveRecordingToFile() {
  if (currentFrameCount == 0) {
    Serial.println("没有录制数据，跳过保存");
    return;
  }

  String filepath = "/" + recording_filename;
  Serial.println("保存文件: " + filepath);

  File file = LittleFS.open(filepath, "w");
  if (!file) {
    Serial.println("无法写入文件");
    return;
  }

  // 写入CSV头
  file.println(
      "timestamp,base_yaw.pos,base_pitch.pos,elbow_pitch.pos,wrist_pitch.pos");

  // 写入数据
  for (int i = 0; i < currentFrameCount; i++) {
    // 模拟时间戳 (50ms per frame)
    float timestamp = 1000.0 + (i * 0.05);

    file.print(timestamp, 3);
    file.print(",");
    file.print(motionBuffer[i].base_yaw, 3);
    file.print(",");
    file.print(motionBuffer[i].base_pitch, 3);
    file.print(",");
    file.print(motionBuffer[i].elbow_pitch, 3);
    file.print(",");
    file.println(motionBuffer[i].wrist_pitch, 3);
  }

  file.close();
  Serial.printf("已保存 %d 帧到 %s\n", currentFrameCount,
                recording_filename.c_str());
}

// ===== 舵机归位 =====
void moveToHome() {
  Serial.println("舵机归位中...");
  for (int i = 0; i < 4; i++) {
    writeServoSafe(servo_list[i].id, servo_list[i].homing, 800, 50);
  }
  delay(1000);
  Serial.println("归位完成");
}
