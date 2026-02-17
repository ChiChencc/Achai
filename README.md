# Achai (AI Agent in C)

Achai 是一个基于 C 语言构建的高性能、轻量级 AI Agent 运行时环境。它专为嵌入式设备（如树莓派、IoT 网关）设计，支持 ReAct 认知架构、工具调用（Function Calling）、技能动态加载以及 MQTT 远程控制。

## ✨ 主要特性

*   **轻量级运行时**: 纯 C 语言编写，低内存占用，适合嵌入式环境。
*   **ReAct 架构**: 实现 "思考-行动-观察" (Think-Act-Observe) 循环，支持复杂任务拆解。
*   **多模态交互**: 支持命令行交互 (REPL) 和 MQTT 远程指令控制。
*   **工具与技能**:
    *   **内置工具**: Shell 命令执行、定时器、闹钟等。
    *   **动态技能**: 支持通过 `skills/` 目录动态加载外部技能配置。
*   **异步架构**: 基于 Reactor 模式的事件驱动设计，集成 Paho MQTT，实现非阻塞 I/O。
*   **长短期记忆**:
    *   **短期记忆**: JSON 文件实时存储最近对话。
    *   **长期记忆**: 基于 SQLite + Vector Search 的归档机制，自动总结并向量化存储重要信息。
*   **模块化设计**: 支持多种 LLM 后端（目前支持火山引擎 Volcengine，架构上支持扩展）。

## 🛠️ 编译指南 (Build)

### 前置依赖

请确保您的系统已安装以下工具和库：

*   **CMake** (>= 3.10)
*   **GCC** 或 **Clang** 编译器
*   **Make**
*   **libcurl** (用于 HTTP 请求)
*   **pthread** (线程支持)

### 编译步骤

1.  **克隆项目**
    ```bash
    git clone <repository_url>
    cd achai
    ```

2.  **创建构建目录并编译**
    ```bash
    mkdir -p build
    cd build
    cmake ..
    make
    ```

3.  **编译结果**
    编译成功后，可执行文件 `Achai` 将生成在 `build/` 目录下。

### 调试模式 (可选)

如果需要开启调试符号及内存检查 (AddressSanitizer):

```bash
cmake -DCMAKE_BUILD_TYPE=Debug ..
make
```

## ⚙️ 配置说明 (Configuration)

Achai 使用 `.env` 文件进行配置。程序启动时会自动在当前目录、父目录或祖父目录查找 `.env` 文件。

请在项目根目录创建 `.env` 文件，并参考以下配置：

```ini
# --- 基础配置 ---
# 工作区目录 (默认: workspace)
ACHAI_WORKSPACE=workspace
# 技能目录 (默认: skills)
ACHAI_SKILLS_DIR=skills
# 日志级别 (0:User, 1:Process, 2:Debug, 3:Error)
ACHAI_LOGGER=2
# 是否输出日志到控制台 (1:开启, 0:关闭)
ACHAI_LOG_TO_CONSOLE=1

# --- LLM 模型配置 ---
# LLM 提供商 (目前支持: volcengine)
LLM_PROVIDER=volcengine
# 模型接入点 ID (例如火山引擎的 Endpoint ID)
LLM_MODEL_ID=ep-20240604055538-2q2h9
# API Key (格式: <PROVIDER>_API_KEY，大写)
VOLCENGINE_API_KEY=your_api_key_here

# --- 记忆与归档配置 ---
# 触发归档的对话条数 (默认: 25)
ACHAI_MEMORY_ARCHIVE_THRESHOLD=25
# 归档后保留的最近条数 (默认: 5)
ACHAI_MEMORY_ARCHIVE_KEEP=5
# 归档时重叠的条数 (默认: 5)
ACHAI_MEMORY_ARCHIVE_OVERLAP=5

# --- Embedding 配置 ---
# Embedding 模型路径 (GGUF 格式)
ACHAI_EMBEDDING_MODEL=models/embedding/bge-small-zh-v1.5-f32.gguf
# 数据库文件路径 (默认: database/achai.db)
ACHAI_DB_PATH=database/achai.db

# --- MQTT 配置 (IoT 集成) ---
# MQTT Broker 地址
MQTT_HOST=localhost
# MQTT 端口
MQTT_PORT=1883
# 客户端 ID
MQTT_CLIENT_ID=achai_device_01
# 订阅的主题 (接收指令)
MQTT_TOPIC_IN=achai/chat/in
# 发布的主题 (发送回复)
MQTT_TOPIC_OUT=achai/chat/out
# (可选) MQTT 用户名和密码
# MQTT_USERNAME=user
# MQTT_PASSWORD=pass
```

## 🚀 使用说明 (Usage)

### 1. 启动 Agent

确保已配置好 `.env` 文件，然后在 `build` 目录下运行：

```bash
./Achai
```

或者通过命令行参数指定模型：

```bash
# 用法: ./Achai [provider] [model_id]
./Achai volcengine ep-2024xxxx
```

### 2. 交互模式

启动后，您可以直接在终端输入自然语言指令与 Agent 交互：

```text
User: 帮我设置一个 5 分钟后的闹钟
Achai: 好的，正在为您设置...
[调用 set_timer 工具]
Achai: 已为您设置好 5 分钟后的闹钟。
```

### 3. MQTT 远程控制

Achai 启动后会自动连接配置的 MQTT Broker。

*   **发送指令**: 向 `achai/chat/in` 主题发布消息。
*   **接收回复**: 订阅 `achai/chat/out` 主题获取 Agent 的响应。

### 4. 目录结构

*   `src/`: 源代码
*   `skills/`: 技能定义文件 (Markdown 格式)
*   `workspace/`: Agent 运行时产生的文件存储位置
*   `AGENTS.md`: 详细的开发与架构文档

## 📝 开发手册

更多关于项目架构、代码结构和开发规范的详细信息，请参阅 [AGENTS.md](AGENTS.md)。
