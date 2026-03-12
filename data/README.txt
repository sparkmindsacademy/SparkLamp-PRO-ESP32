这个文件夹包含动作CSV文件，将通过LittleFS上传到ESP32C3

上传步骤（Arduino IDE）：
1. 安装 ESP32 LittleFS 上传插件
2. 将CSV文件放在 data/ 文件夹
3. 工具 -> ESP32 Sketch Data Upload

CSV文件格式：
timestamp,base_yaw.pos,base_pitch.pos,elbow_pitch.pos,wrist_pitch.pos
