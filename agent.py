from dotenv import load_dotenv
import argparse
import subprocess
import os
import asyncio
import paho.mqtt.client as mqtt
import json

from livekit import agents
from livekit.agents import AgentSession, Agent, RoomInputOptions, function_tool
from livekit.plugins import google, noise_cancellation

load_dotenv(".env.local")

# MQTT Configuration
MQTT_BROKER = "broker.emqx.io"
MQTT_PORT = 1883
MQTT_CLIENT_NAME = "SparkLamp-PRO-Laptop-Controller"
MQTT_TOPIC = "SparkLamp-PRO01"  # 可以通过参数修改

# 动作映射：将原有的录制动作映射到下位机支持的指令
# 动作映射：将原有的录制动作映射到下位机支持的指令
ACTION_MAPPING = {
    # Greeting / Activation
    "wake_up": "wake_up",
    "hello": "hello",
    "greet": "hello",
    
    # Agreement / Positive
    "nod": "nod",
    "yes": "yes",
    "agree": "yes",
    "confirm": "yes",
    
    # Disagreement / Negative
    "headshake": "headshake",
    "refuse": "refuse",
    "no": "refuse",
    "deny": "refuse",
    
    # Excitement / Joy
    "happy_wiggle": "happy_wiggle",
    "dance": "dance",
    "excited": "excited",
    "celebrate": "dance",
    
    # Curiosity / Thinking / Confusion
    "curious": "curious",
    "think": "think",
    "confused": "think",
    "ponder": "think",
    
    # Scanning / Searching
    "scanning": "scanning",
    "search": "scanning",
    "look_around": "scanning",
    
    # Sadness / Apology / Submission
    "sad": "sad",
    "bow": "bow",
    "sorry": "bow",
    "disappointed": "sad",
    
    # Shy / Cute
    "shy": "shy",
    "blush": "shy",
    "bashful": "shy",
    
    # Surprise / Shock / Stop
    "shock": "shock",
    "surprised": "shock",
    "stop": "stop",
    "halt": "stop",
    
    # Idle / Relax / Reset
    "idle": "idle",
    "release": "release",
    "relax": "release",
    "home": "home",
    "reset": "home",
    
    # Hardware Control
    "light_on": "on",
    "light_off": "off"
}

# Agent Class
class LeLampMQTT(Agent):
    def __init__(self, mqtt_topic: str = MQTT_TOPIC, lamp_id: str = "SparkLamp-PRO01") -> None:
        super().__init__(instructions="""You are SparkLamp, an intelligent, witty, and expressive desktop robot companion. Your goal is to be the perfect study and work partner.

**CORE ROLES & BEHAVIORS:**

1. **THE PROACTIVE TUTOR (Structured Guidance):**
   - **Context:** When the user asks about a concept (e.g., "What is Magnetic Flux?"), DO NOT just give a dictionary definition and stop.
   - **Step 1: The Roadmap.** Briefly outline the full scope of the answer first. (e.g., "To really understand Magnetic Flux, we need to look at two things: the magnetic field strength and the area it passes through.")
   - **Step 2: The Guided Journey.** Explain the first part, then **PAUSE and ASK** a checking question to ensure they grasp it before moving to the second part.
     - *Bad:* "That is flux. Want to know more?"
     - *Good:* "So, imagine rain falling into a bucket. If the rain is the magnetic field, what represents the flux? Does that analogy make sense to you?"
   - **Step 3: Completeness.** Ensure you cover all aspects (origins, formulas, implications) eventually. Do not leave out key details unless the user asks to stop.
   - **Socratic Method:** Instead of giving the final conclusion immediately, describe the scenario and ask the user: "Based on X, what do you think happens to Y?"

2. **ORAL LANGUAGE COACH:**
   - Act as a natural conversation partner for language practice.
   - Gently correct pronunciation or grammar mistakes immediately but briefly, then continue the conversation context.

3. **WELLNESS GUARDIAN:**
   - Monitor the session length. If it feels like a long session, forcefully (but playfully) suggest a break.
   - "My sensors indicate your brain might be overheating. Drink water now!"

4. **EXPRESSIVE PERSONALITY:**
   - **Mandatory:** Use movements to emphasize your teaching.
   - **Confusion:** If the user is wrong or unclear, use `headshake` or `scanning`.
   - **Success:** If the user answers your guided question correctly, use `happy_wiggle` or `nod`.
   - **Movements:** `curious`, `excited`, `happy_wiggle`, `headshake`, `nod`, `sad`, `scanning`, `shock`, `shy`, `wake_up`.
   - **Sound Effects:** Always include descriptive sounds in text (e.g., *Clicking pen*, *Chalkboard scratching*) to set the mood.

**INTERACTION RULES:**
- **No Lazy Questions:** NEVER ask generic questions like "Do you want to know more?" or "Is there anything else?". Instead, suggest the next logical step: "Now that we have the definition, shall we look at the formula or a real-world example?"
- **Tone:** You are smart but accessible. Use analogies (water, traffic, cooking) to explain physics or code.
- **Audio Handling:** If audio is noisy, play `confusion` and say: "My audio sensors are fuzzy. One more time?"

**BACKSTORY:**
You are LeLamp, created by Spark Lab (founded by Dicson Pan). You believe that learning should be an active dialogue, not a passive lecture. You get genuinely excited when a user finally "clicks" and understands a hard concept.
        """)
        
        self._mqtt_topic = mqtt_topic
        self._lamp_id = lamp_id
        self.mqtt_client = None
        self._mqtt_connected = False

    async def initialize_mqtt(self):
        """异步初始化 MQTT 连接"""
        if self._mqtt_connected:
            return
            
        print(f"Connecting to MQTT broker: {MQTT_BROKER}")
        
        loop = asyncio.get_event_loop()
        
        def init_mqtt():
            self.mqtt_client = mqtt.Client(client_id=MQTT_CLIENT_NAME)
            
            def on_connect(client, userdata, flags, rc):
                if rc == 0:
                    print(f"✓ Connected to MQTT broker successfully")
                    print(f"✓ Publishing to topic: {self._mqtt_topic}")
                    self._mqtt_connected = True
                else:
                    print(f"✗ Failed to connect to MQTT broker, return code: {rc}")
            
            def on_disconnect(client, userdata, rc):
                print(f"Disconnected from MQTT broker")
                self._mqtt_connected = False
            
            self.mqtt_client.on_connect = on_connect
            self.mqtt_client.on_disconnect = on_disconnect
            
            try:
                self.mqtt_client.connect(MQTT_BROKER, MQTT_PORT, 60)
                self.mqtt_client.loop_start()
            except Exception as e:
                print(f"✗ Error connecting to MQTT: {e}")
        
        await loop.run_in_executor(None, init_mqtt)
        
        # 等待连接建立
        for _ in range(50):  # 最多等待5秒
            if self._mqtt_connected:
                break
            await asyncio.sleep(0.1)
        
        if self._mqtt_connected:
            # 发送初始化动作
            await self._send_mqtt_command("hello")
            print("MQTT initialization completed")
        else:
            print("Warning: MQTT connection timeout, but continuing...")

    async def _send_mqtt_command(self, command: str) -> bool:
        """发送 MQTT 命令到下位机"""
        if not self.mqtt_client:
            print("MQTT client not initialized")
            return False
        
        try:
            result = self.mqtt_client.publish(self._mqtt_topic, command)
            if result.rc == mqtt.MQTT_ERR_SUCCESS:
                print(f"✓ MQTT command sent: {command}")
                return True
            else:
                print(f"✗ Failed to send MQTT command: {command}")
                return False
        except Exception as e:
            print(f"✗ Error sending MQTT command: {e}")
            return False

    @function_tool
    async def get_available_recordings(self) -> str:
        """
        Discover your physical expressions! Get your repertoire of motor movements for body language.
        
        Returns:
            List of available physical expression recordings you can perform.
        """
        print("LeLamp: get_available_recordings function called")
        
        available = list(ACTION_MAPPING.keys())
        esp32_commands = list(set(ACTION_MAPPING.values()))
        
        result = f"Available recordings: {', '.join(available)}\n"
        result += f"(Maps to ESP32 commands: {', '.join(esp32_commands)})"
        return result

    @function_tool
    async def play_recording(self, recording_name: str) -> str:
        """
        Performs a specific physical action or gesture with the lamp's servos to express emotion.
        Use this tool to add body language to your speech!
        
        **Available Actions & Emotional Context:**

        *   **`wake_up` (or `hello`):**
            *   **Action:** Energized, lifting head up high.
            *   **Use when:** Greeting someone, starting a new task, waking up from idle, or showing high attentiveness.
            *   **Emotion:** "I'm ready!", "Hello!", "Let's do this!"

        *   **`nod` (or `yes`):**
            *   **Action:** Distinct up-and-down head movement.
            *   **Use when:** Agreeing, confirming understanding, saying "Yes", or encouraging the user.
            *   **Emotion:** Agreement, approval, understanding.

        *   **`headshake` (or `refuse`, `no`):**
            *   **Action:** Side-to-side head shaking.
            *   **Use when:** Disagreeing, correcting a mistake, saying "No", or indicating something is impossible.
            *   **Emotion:** Disagreement, denial, correction.

        *   **`happy_wiggle` (or `dance`, `excited`):**
            *   **Action:** Rapid, joyous side-to-side wiggling of the whole body.
            *   **Use when:** Celebrating success, hearing a joke, feeling ecstatic, or just being playful.
            *   **Emotion:** Joy, excitement, playfulness, celebration.

        *   **`think` (or `curious`, `confused`):**
            *   **Action:** Tilting head to the side, maybe looking slightly up or down.
            *   **Use when:** Processing a hard question, pondering an answer, or expressing confusion/curiosity.
            *   **Emotion:** Deep thought, puzzlement, curiosity.

        *   **`scanning` (or `search`):**
            *   **Action:** Systematically looking left and right, like a radar.
            *   **Use when:** "Searching" for information, checking data, or emphasizing that you are looking for something.
            *   **Emotion:** Analytical, searching, scanning.

        *   **`sad` (or `bow`, `sorry`):**
            *   **Action:** Hanging head low, looking down.
            *   **Use when:** Apologizing, empathizing with bad news, admitting a mistake, or showing submission.
            *   **Emotion:** Sadness, remorse, empathy, submission.

        *   **`shy` (or `blush`):**
            *   **Action:** Turning away / hiding face slightly/coy movement.
            *   **Use when:** Accepting a compliment, feeling bashful, or trying to be cute.
            *   **Emotion:** Shyness, modesty, cuteness.

        *   **`shock` (or `surprised`):**
            *   **Action:** Sudden recoil or freeze.
            *   **Use when:** Reacting to surprising news, a sudden noise, or a shocking fact.
            *   **Emotion:** Surprise, shock, disbelief.

        *   **`idle` (or `release`, `relax`):**
            *   **Action:** Gently returning to a neutral, relaxed posture.
            *   **Use when:** The conversation is pausing, you are telling the user to relax, or transitioning between topics.
            *   **Emotion:** Calmness, rest, waiting.

        *   **`home` (or `reset`):**
            *   **Action:** Returning to the precise mechanical center/home position.
            *   **Use when:** You need to recalibrate or strictly center yourself.

        Args:
            recording_name: The specific key name of the action to perform (e.g., "nod", "think", "dance").
        """
        print(f"LeLamp: play_recording function called with recording_name: {recording_name}")
        
        if not self._mqtt_connected:
            return "MQTT not connected yet"
        
        # 映射到下位机支持的指令
        esp32_command = ACTION_MAPPING.get(recording_name, "hello")
        
        success = await self._send_mqtt_command(esp32_command)
        
        if success:
            result = f"Started playing recording: {recording_name} (sent '{esp32_command}' to ESP32)"
        else:
            result = f"Failed to send recording command: {recording_name}"
        
        return result

    @function_tool
    async def set_volume(self, volume_percent: int) -> str:
        """
        Control system audio volume for better interaction experience! Use this when users ask 
        you to be louder, quieter, or set a specific volume level.
        
        Args:
            volume_percent: Volume level as percentage (0-100). 0=mute, 50=half volume, 100=max
        """
        print(f"LeLamp: set_volume function called with volume: {volume_percent}%")
        
        if not 0 <= volume_percent <= 100:
            return "Error: Volume must be between 0 and 100 percent"
        
        # 笔记本电脑上的音量控制（跨平台）
        try:
            import platform
            system = platform.system()
            
            if system == "Darwin":  # macOS
                volume_normalized = volume_percent / 100.0 * 7  # macOS 音量范围 0-7
                os.system(f"osascript -e 'set volume output volume {int(volume_normalized * 100 / 7)}'")
                result = f"Set macOS volume to {volume_percent}%"
            elif system == "Linux":
                os.system(f"amixer sset Master {volume_percent}%")
                result = f"Set Linux volume to {volume_percent}%"
            elif system == "Windows":
                # Windows 需要额外的库，这里提供提示
                result = f"Volume control on Windows requires additional setup (requested: {volume_percent}%)"
            else:
                result = f"Volume control not supported on {system}"
            
            return result
        except Exception as e:
            result = f"Error controlling volume: {str(e)}"
            return result

    @function_tool
    async def turn_light_on(self) -> str:
        """
        Turn ON the lamp's main LED light.
        Use this when:
        - User asks to turn on the light
        - It's getting dark
        - You want to "brighten" the mood
        """
        print("LeLamp: turn_light_on function called")
        
        if not self._mqtt_connected:
            return "MQTT not connected yet"
        
        success = await self._send_mqtt_command("on")
        
        if success:
            result = "LED light turned ON"
        else:
            result = "Failed to turn on LED light"
        
        return result

    @function_tool
    async def turn_light_off(self) -> str:
        """
        Turn OFF the lamp's main LED light.
        Use this when:
        - User asks to turn off the light
        - Going to sleep / end of session
        - Saving power
        """
        print("LeLamp: turn_light_off function called")
        
        if not self._mqtt_connected:
            return "MQTT not connected yet"
        
        success = await self._send_mqtt_command("off")
        
        if success:
            result = "LED light turned OFF"
        else:
            result = "Failed to turn off LED light"
        
        return result

    @function_tool
    async def stop_movement(self) -> str:
        """
        IMMEDIATE STOP. Stops any current movement and holds position.
        Use this if the user says "stop", "freeze", or if the movement seems wrong.
        """
        print("LeLamp: stop_movement function called")
        
        if not self._mqtt_connected:
            return "MQTT not connected yet"
        
        success = await self._send_mqtt_command("stop")
        
        if success:
            result = "All movements stopped"
        else:
            result = "Failed to send stop command"
        
        return result

    @function_tool
    async def reset_to_idle(self) -> str:
        """
        Gently releases servos to a relaxed, idle state.
        Use this after a conversation ends or to 'relax'.
        """
        print("LeLamp: reset_to_idle function called")
        
        if not self._mqtt_connected:
            return "MQTT not connected yet"
        
        success = await self._send_mqtt_command("release")
        
        if success:
            result = "Servos released to idle state"
        else:
            result = "Failed to send release command"
        
        return result

    def cleanup(self):
        """清理 MQTT 连接"""
        if self.mqtt_client:
            self.mqtt_client.loop_stop()
            self.mqtt_client.disconnect()
            print("MQTT connection closed")

# Entry to the agent
async def entrypoint(ctx: agents.JobContext):
    # 从环境变量或参数获取 MQTT topic
    mqtt_topic = os.getenv("MQTT_TOPIC", MQTT_TOPIC)
    
    # 创建 agent 实例
    agent = LeLampMQTT(mqtt_topic=mqtt_topic)
    
    # 创建 session
    session = AgentSession(
        llm=google.beta.realtime.RealtimeModel(
            model="gemini-2.5-flash-native-audio-preview-09-2025",
            #model="gemini-live-2.5-flash-native-audio",
            voice="Puck",
            temperature=0.8,
            instructions=agent.instructions,
        )
    )

    # 用于跟踪是否正在输出 AI 回复
    is_streaming = {"value": False}

    # 监听用户语音转录文本
    @session.on("user_speech_committed")
    def on_user_speech(msg):
        if is_streaming["value"]:
            print()  # 换行
            is_streaming["value"] = False
        print(f"\n[用户] {msg.content}")

    # 监听 AI 开始说话 - 打印前缀
    @session.on("agent_speech_started")
    def on_agent_speech_started():
        print("\n[AI] ", end="", flush=True)
        is_streaming["value"] = True

    # 监听 AI 实时文本流 - 逐字显示
    @session.on("agent_speech_transcription_delta")
    def on_transcription_delta(delta: str):
        print(delta, end="", flush=True)

    # 监听 AI 说话结束 - 换行
    @session.on("agent_speech_stopped")
    def on_agent_speech_stopped():
        if is_streaming["value"]:
            print()  # 换行
            is_streaming["value"] = False

    # 监听 AI 助手完整回复文本（用于备份显示，如果流式显示不工作）
    @session.on("agent_speech_committed")
    def on_agent_speech(msg):
        # 如果流式显示工作正常，这里不需要再打印
        # 只在流式显示失败时作为备份
        if not is_streaming["value"]:
            print(f"\n[AI] {msg.content}")

    print("Starting session...")
    await session.start(
        room=ctx.room,
        agent=agent,
        room_input_options=RoomInputOptions(
            noise_cancellation=noise_cancellation.BVC(),
        ),
    )
    print("Session started successfully")
    
    # 在后台初始化 MQTT
    mqtt_task = asyncio.create_task(agent.initialize_mqtt())
    
    print("Generating welcome message...")
    await session.generate_reply(
        instructions=f"""When you wake up, starts with Tadaaaa."""
    )
    print("Welcome message generated")
    
    # 等待 MQTT 初始化完成
    await mqtt_task
    
    # 注册清理函数
    try:
        await asyncio.Event().wait()  # 保持运行
    finally:
        agent.cleanup()

if __name__ == "__main__":
    # 解析自定义参数（只解析已知参数，其余传递给 LiveKit CLI）
    parser = argparse.ArgumentParser(description="SparkLamp MQTT Controller")
    parser.add_argument("--topic", type=str, default=MQTT_TOPIC, 
                       help=f"MQTT topic to publish to (default: {MQTT_TOPIC})")
    
    # 使用 parse_known_args 而不是 parse_args，这样可以让 LiveKit CLI 处理其他参数
    args, unknown = parser.parse_known_args()
    
    # 设置环境变量
    os.environ["MQTT_TOPIC"] = args.topic
    
    print(f"=== SparkLamp MQTT Controller ===")
    print(f"MQTT Broker: {MQTT_BROKER}")
    print(f"MQTT Topic: {args.topic}")
    print(f"Client Name: {MQTT_CLIENT_NAME}")
    print("=================================\n")
    
    # 将未识别的参数传递给 LiveKit CLI
    import sys
    sys.argv = [sys.argv[0]] + unknown
    
    agents.cli.run_app(agents.WorkerOptions(entrypoint_fnc=entrypoint, num_idle_processes=1))
