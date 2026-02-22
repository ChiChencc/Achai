# ACHAI 开发手册

## 开发原则

涉及到json数据处理时，请调用cJSON.c中的工具
涉及到字符串处理时，请调用utils/sds.h中的工具（sds库）
编译项目时，进入build目录，执行cmake .. && make

## 内存管理规范 (Memory Management)

本项目使用了自定义的内存分配器 (`src/utils/json_allocator.c`) 来优化 cJSON 的内存使用。为了避免内存错误（如 heap-buffer-overflow 或 double-free），必须严格遵守以下规范：

1.  **cJSON 对象管理**:
    *   创建: 使用 `cJSON_CreateObject`, `cJSON_CreateArray` 等标准 API。
    *   销毁: 必须使用 `cJSON_Delete(root)` 销毁根对象。

2.  **cJSON 字符串释放**:
    *   **规则**: 所有由 `cJSON_Print`, `cJSON_PrintUnformatted`, `cJSON_PrintBuffered` 返回的字符串，**必须**使用 `cJSON_free()` 释放。
    *   **禁止**: 严禁使用标准库的 `free()` 释放 cJSON 生成的字符串。
    *   *原因*: cJSON 可能配置了自定义的内存池钩子 (Hooks)，标准 `free()` 无法正确处理自定义分配器的元数据（Header）。

3.  **工具函数返回值 (Tools)**:
    *   **规则**: 所有工具函数 (`tool_func_t`) 返回的字符串结果，**必须**使用 `cJSON` 的分配器分配。
    *   **推荐**: 使用 `cJSON_strdup` (定义在 `tools/tool_wrapper.h`) 来复制字符串。
    *   **禁止**: 严禁直接返回 `strdup()` (标准 malloc) 分配的字符串，因为 Agent 框架层会统一调用 `cJSON_free()` 来释放工具的返回值。
    *   *例外*: 如果返回的是 `cJSON_Print` 的结果，直接返回即可（因为它已经使用了正确的分配器）。

## 项目愿景与目标 (Vision & Goals)

### 核心目的
本项目旨在通过从零构建一个 C 语言版本的 AI Agent

---

## 项目架构 (Architecture)

### 目录结构
```text
achai/
├── CMakeLists.txt       # CMake 构建脚本 (替代 Makefile)
├── cmake/               # CMake 辅助脚本
│   └── arm_toolchain.cmake # 交叉编译工具链配置
├── README.md            # 项目说明文档
├── AGENTS.md            # 开发手册与架构文档
├── include/             # 公共头文件
├── third_party/         # [外部] 第三方库依赖
│   ├── paho.mqtt.c/     # Eclipse Paho MQTT C Client
│   └── llama.cpp/       # LLM 推理库 (作为子模块)
├── models/              # [模型] 本地模型存放 (whisper/llama)
│   └── embedding/       # Embedding 模型存放
├── memory/              # [记忆] 长期记忆数据库
├── prompt/              # [提示词] 系统提示词模板
├── logs/                # [日志] 运行时日志
├── workspace/           # [工作区] Agent 运行时文件操作目录
├── src/                 # 源代码目录
│   ├── main.c           # 程序入口与初始化 (主线程)
│   ├── common.h         # 全局宏定义、错误码
│   │
│   ├── embedding/       # [小脑] 本地模型推理层
│   │   ├── embedding.cpp # 向量生成 (Embedding)
│   │   └── embedding.h   # 向量模块接口
│   │
│   ├── network/         # [大脑] 云端通信层
│   │   ├── llm_client.c      # 云端 LLM API 客户端 (抽象层)
│   │   ├── llm_client.h      # LLM 客户端接口定义 (Request/Response)
│   │   ├── model_driver/     # 模型驱动层
│   │   │   └── model_driver_volcengine.c # 火山引擎驱动
│   │   ├── connectivity.c    # 网络状态检测 (Ping/DNS)
│   │   └── mqtt_client.c     # MQTT 消息收发 (Paho MQTT)
│   │
│   ├── mcp/             # [新] MCP 协议实现
│   │   ├── client/      # HTTP/Process 客户端
│   │   ├── manager/     # Server 管理与工具发现
│   │   ├── transport/   # 传输层适配
│   │   └── common/      # 协议定义
│   │
│   ├── core/            # [灵魂] 核心逻辑层
│   │   ├── agent.c      # ReAct 主循环 (Think -> Act -> Observe)
│   │   ├── agent.h      # Agent 结构与接口定义
│   │   ├── memory.c     # 长期记忆管理 (SQLite + Vector)
│   │   ├── memory.h     # 记忆模块接口
│   │   ├── context.c    # 上下文初始化与动态构建 (Context Construction)
│   │   ├── context.h    # 上下文数据结构定义
│   │   ├── scheduler.c  # 任务调度器 (Timer/Alarm)
│   │   └── ipc.c        # 线程间通信 (Pipe)
│   │
│   ├── skill/           # [技能] 技能处理模块
│   │   ├── skills.c     # Skill 加载与解析模块
│   │   └── skills.h     # Skill 模块接口
│   │
│   ├── tools/           # [手] 工具执行层
│   │   ├── registry.c   # 本地函数注册表 (Function Calling 映射)
│   │   ├── tool_list.c  # 工具注册列表
│   │   ├── tools.h      # 工具接口定义
│   │   └── definitions/ # 具体工具实现
│   │       ├── run_shell.c
│   │       ├── timer.c      # 定时器与闹钟实现
│   │       └── tool_memory.c # 记忆检索工具
│   └── utils/           # [基石] 通用工具库
│       ├── cJSON.c      # JSON 解析器
│       ├── cJSON.h      # JSON 头文件
│       ├── logger.c     # 日志系统
│       ├── logger.h     # 日志头文件
│       ├── env_loader.c # 统一环境变量加载
│       ├── bootstrap.c  # 运行时环境初始化
│       ├── thread_pool.c # 线程池实现
│       ├── sqlite-vec.c # SQLite 向量扩展
│       └── string_utils.c
└── skills/              # [技能] 技能定义目录
    ├── user-hobby/      # 示例技能
    │   └── SKILL.md     # 技能描述与元数据
    └── ...
```

## 目前开发进度

### 已完成 (Completed)
1.  **基础设施 (Infrastructure)**
    *   [x] **Build System**: 迁移至 `CMake`，支持本地编译 (`build.sh`) 和 ARM 交叉编译 (`build_arm.sh`)。
        *   支持自动下载并静态编译 `libcurl`, `openssl`, `zlib` 依赖，解决嵌入式环境依赖缺失问题。
    *   [x] **Env Loader**: 实现了统一的 `.env` 加载器 (`utils/env_loader.c`)，支持智能查找父目录。
    *   [x] **Bootstrap**: 实现了运行时环境初始化 (`utils/bootstrap.c`)，自动创建 `workspace` 和 `skills` 目录。
    *   [x] `utils/logger`: 实现了支持日志级别 (`LOG_LEVEL_USER`, `LOG_LEVEL_PROCESS`, `LOG_LEVEL_DEBUG`) 和 `.env` 配置 (`ACHAI_LOGGER=1`) 的日志系统。
    *   [x] `utils/cJSON`: 集成 cJSON 库用于 JSON 处理。
    *   [x] `utils/sds`: 集成 SDS (Simple Dynamic Strings) 库用于高效字符串处理。

2.  **网络层 (Network Layer)**
    *   [x] `network/llm_client`: 实现了通用的 LLM 客户端接口。
    *   [x] `network/model_driver`: 实现了火山引擎 (Volcengine) 的驱动适配 (`model_driver_volcengine.c`)。
    *   [x] **MQTT Integration**: 
        *   集成了 `Paho MQTT C` 库。
        *   实现了 `MqttClient` (`network/mqtt_client.c`)。
        *   实现了基于 Pipe 的 **IPC 机制** (`core/ipc.c`)，将 MQTT 消息流无缝接入主事件循环。
        *   支持双向通信：`achai/chat/in` (接收) 和 `achai/chat/out` (回复/提醒)。

3.  **核心逻辑 (Core Logic)**
    *   [x] `core/context`: 实现了结构化的上下文构建 (`Context Construction`)，支持 XML 风格的 Prompt 组装 (`<sys>`, `<skill_list>`, `<react>`, 等)。
    *   [x] **System Prompt**: 实现了 System Prompt 的外部化 (`prompt/system_prompt.md`)，便于动态调整 Agent 设定。
    *   [x] **System Info**: 自动注入当前时间 (`Current Time`) 和星期 (`Current Weekday`) 到 System Prompt。
    *   [x] `core/skills`: 实现了 Skill 动态加载机制，能够扫描 `skills/` 目录并解析 `SKILL.md` 的 Front Matter (YAML 头部元数据)。
    *   [x] `core/agent`: 实现了 **ReAct 循环** (`Think -> Act -> Observe`)。
        *   支持 JSON 格式的 Action 指令解析 (`Act1` ~ `Act5`)。
        *   支持工具调用 (`use_tool`)、技能加载 (`load_skill`) 和删除 (`delete_skill`)。
        *   实现了基于 `Finished: True` 字段的循环终止条件。
        *   支持提取最终回复 (`Answer: ...`)。
    *   [x] **Scheduler**: 实现了单线程事件循环的任务调度器 (`src/core/scheduler.c`)，支持 `select()` 监听 I/O 和定时任务唤醒。

4.  **工具与技能 (Tools & Skills)**
    *   [x] **Real Tools**: 
        *   `run_shell`: 支持 `fork/exec/pipe` 执行 Shell 命令。
        *   `read_file`: 支持读取工作区内的文件内容。
        *   `write_file`: 支持向工作区内的文件写入内容。
        *   `set_timer`: 支持自然语言倒计时 (e.g., "10s", "1h30m")。
        *   `set_alarm`: 支持复杂模式闹钟 (Relative/Weekday/Absolute JSON schema)。
        *   `get_iot_status`: 获取 IoT 设备状态。
        *   `set_iot`: 控制 IoT 设备。
    *   [x] **Tool Registry**: 实现了静态工具注册机制 (`src/tools/tool_list.c`)。
    *   [x] **Skills**: 定义了 `user-hobby` 示例技能，并支持动态加载。

5.  **记忆与存储 (Memory & Storage)**
    *   [x] **SQLite Persistence**:
        *   集成 `SQLite` 用于长期记忆存储。
        *   实现了 `archives` 表存储对话摘要，`vec_archives` 表存储向量数据。
    *   [x] **Vector Search**:
        *   集成 `llama.cpp` (Embedding Mode) 用于生成文本向量。
        *   集成 `sqlite-vec` 扩展，支持静态链接 (`SQLITE_CORE`)。
        *   实现了 SIMD 指令集自动检测与开启 (AVX for x86, NEON for ARM)，大幅提升向量检索性能。
        *   实现了基于余弦相似度的历史记忆检索 (`memory_search_history`)。
        *   修复了 Embedding Pooling 策略，支持 BGE/BERT 架构模型的 CLS Pooling，解决距离为 0 的问题。
    *   [x] **Auto-Archiving**:
        *   实现了基于阈值的自动归档策略 (`memory_check_and_archive`)。
        *   支持配置归档阈值 (`THRESHOLD`)、保留条数 (`KEEP`) 和重叠条数 (`OVERLAP`)，实现上下文平滑过渡。
        *   实现了双层记忆架构：短期记忆 (JSON) + 长期记忆 (SQLite)。

6.  **MCP 协议 (Model Context Protocol)**
    *   [x] **Core Implementation**: 实现了完整的 MCP 客户端协议 (`src/mcp/`)，支持 JSON-RPC 2.0。
    *   [x] **Transports**: 
        *   **Stdio**: 基于进程的传输 (`mcp/client/process_client.c`)，支持 `fork/exec` 启动本地 Server。
        *   **Streamable HTTP**: 实现了基于 POST 的流式传输 (`mcp/client/http_client.c`)，替代了旧版 SSE。支持 `Mcp-Session-Id` 会话保持。
    *   [x] **Manager**: 实现了 `McpManager` (`mcp/manager/manager.c`)，支持通过 `mcp_config.json` 配置多 Server。
        *   支持自动解包 Agent 的工具参数 (`Args` array -> `arguments` object) 以适配 MCP 规范。
    *   [x] **Tool Discovery**: 实现了 `tools/list` 协议，自动发现 MCP Server 提供的工具。
    *   [x] **Integration**: 实现了动态工具注册 (`Dynamic Registration`)，将 MCP 工具映射为 Agent 可用的本地工具 (`tools_register`)。

7.  **IoT 集成 (Internet of Things)**
    *   [x] **Config Management**: 支持通过 `iot_config.json` 动态加载设备配置（名称、Topic、类型、权限）。
    *   [x] **Device Control**: 
        *   `read` 权限设备：自动订阅 MQTT Topic，实时更新本地数据库 (`iot.db`)。
        *   `write` 权限设备：提供 `set_iot` 工具，向指定 MQTT Topic 发布控制指令。
    *   [x] **State Persistence**: 使用 SQLite (`iot.db`) 持久化存储设备最新状态，支持离线查询。
    *   [x] **Tools**:
        *   `get_iot_status`: 查询设备实时状态（从本地 DB 读取，无需等待 MQTT 回包）。
        *   `set_iot`: 控制设备（直接发布 MQTT 消息）。

### 待开发 (Planned)
*   **Local LLM**: 集成 llama.cpp (Generation Mode)。
*   **Deployment**: 守护进程化、多线程支持。
