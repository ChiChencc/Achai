# Linux 系统编程实战：从零构建 C 语言 AI Agent (WSL -> Raspberry Pi)

这份规划旨在帮助你通过复刻 `nanobot` 项目，系统性地掌握 Linux 系统编程的核心技能。项目采用 **Windows (WSL2) 开发 -> 交叉编译 -> 树莓派部署** 的工业级工作流。

---

## 📅 项目概览

*   **总预计耗时**: 4 - 6 周 (业余时间)
*   **核心目标**: 掌握进程管理、IPC、网络编程、交叉编译、守护进程。
*   **最终产物**: 一个运行在树莓派上的 C 语言二进制程序，能通过 API 调用 LLM，并执行本地 Shell 命令。

---

## 📂 项目结构规划 (Project Structure)

在开始编码前，我们先定义好标准的文件结构，避免后期混乱。

```text
nanobot-c/
├── Makefile             # 项目构建脚本 (Phase 5)
├── README.md            # 项目文档
├── src/
│   ├── main.c           # 程序入口
│   ├── common.h         # 通用宏定义和数据结构
│   ├── core/
│   │   ├── agent.c      # Agent 主循环逻辑
│   │   ├── agent.h
│   │   ├── memory.c     # 对话历史管理
│   │   └── memory.h
│   ├── tools/
│   │   ├── executor.c   # Shell 命令执行器
│   │   ├── executor.h
│   │   └── registry.c   # 工具注册表
│   ├── network/
│   │   ├── llm_client.c # LLM API 客户端
│   │   └── llm_client.h
│   └── utils/
│       ├── cJSON.c      # 第三方 JSON 库
│       └── cJSON.h
└── include/             # 头文件目录 (可选)
```

---

## ️ 第一阶段：环境搭建与交叉编译工具链 (基础篇)

**目标**: 打通 WSL 到树莓派的开发链路，实现 "Hello World" 的跨平台运行。
**难度**: ⭐⭐
**耗时**: 3 - 5 小时
**参考**: Linux Kernel Build Docs, GNU Make Manual

### 1.1 WSL 开发环境准备
在 Windows 上安装 WSL2 (Ubuntu 22.04/24.04)，并配置基础工具。

```bash
# 更新源
sudo apt update && sudo apt upgrade -y

# 安装基础构建工具 (make, gcc, gdb)
sudo apt install build-essential git cmake -y
```

### 1.2 安装交叉编译工具链
这是最关键的一步。我们需要在 x86 的电脑上生成 ARM64 (树莓派) 的机器码。

```bash
# 确认树莓派架构 (在树莓派上运行 `uname -m`)
# 如果是 aarch64 (推荐):
sudo apt install gcc-aarch64-linux-gnu -y

# 如果是 armv7l (老旧系统):
# sudo apt install gcc-arm-linux-gnueabihf -y
```

### 1.3 配置免密部署
为了让 `make deploy` 能自动上传文件，需要配置 SSH Key。

```bash
# 在 WSL 中生成密钥 (一路回车)
ssh-keygen -t rsa

# 将公钥发送给树莓派
# 替换 user@ip 为你树莓派的实际用户和IP
ssh-copy-id pi@192.168.1.xxx
```

### 1.4 验证交叉编译
编写 `main.c` 并测试：

```bash
# 1. 本地测试 (x86)
gcc main.c -o agent_local
./agent_local

# 2. 交叉编译 (ARM64)
aarch64-linux-gnu-gcc main.c -o agent_pi
file agent_pi 
# 输出应包含: ELF 64-bit LSB executable, ARM aarch64

# 3. 发送并运行
scp agent_pi pi@192.168.1.xxx:~/
ssh pi@192.168.1.xxx "~/agent_pi"
```

---

## 🧠 第二阶段：让它说话 - 模型 API 调用 (网络篇)

**目标**: 实现最基础的 LLM 对话功能。Agent 能发送请求给 OpenAI/DeepSeek，并打印回复。
**知识点**: HTTP 协议, JSON 序列化, `libcurl` 使用。
**参考模块**: [nanobot/providers/litellm_provider.py](file:///e:/Git_Project/nanobot/nanobot/providers/litellm_provider.py)
**难度**: ⭐⭐⭐
**耗时**: 1 周

### 2.1 引入依赖库
*   下载 `cJSON` (仅需 `cJSON.c` 和 `cJSON.h`) 放入 `src/utils/`。
*   安装 `libcurl` 开发库 (参考阶段一的交叉编译库安装)。

### 2.2 开发 `src/network/llm_client.h`
```c
// 定义单次对话接口
char* simple_chat(const char *api_key, const char *model, const char *user_message);
```

### 2.3 开发 `src/network/llm_client.c`
1.  **Curl Init**: 初始化 `libcurl`。
2.  **Construct JSON**: 使用 `cJSON` 构建请求体：
    ```json
    {
      "model": "deepseek-chat",
      "messages": [{"role": "user", "content": "Hello!"}]
    }
    ```
3.  **Send Request**: 设置 Header (`Authorization`), 发送 POST 请求。
4.  **Parse Response**: 解析返回的 JSON，提取 `content` 字符串并返回。

### 2.4 验证
编写测试程序，运行后终端应显示 AI 的回复。

---

## �️ 第三阶段：让它做事 - 工具函数与结构化输出 (解析篇)

**目标**: 让 Agent 能够调用本地 C 函数。重点是解析 LLM 的结构化输出 (Function Calling)。
**知识点**: JSON 解析进阶, 函数指针, 结构化 Prompt。
**参考模块**: 
*   [nanobot/agent/tools/shell.py](file:///e:/Git_Project/nanobot/nanobot/agent/tools/shell.py) (Shell 工具定义)
*   **OpenCode**: `OpenAI Function Calling` 格式
**难度**: ⭐⭐⭐⭐
**耗时**: 1.5 周

### 3.1 开发 `src/tools/executor.c` (基础命令执行)
实现 `run_shell_command(char *cmd)`。
*   使用 `fork()` + `exec()` + `pipe()` 执行命令并捕获输出 (核心系统编程技能)。

### 3.2 定义工具注册表 (`src/tools/registry.c`)
创建一个简单的工具映射表：
```c
typedef char* (*ToolFunc)(const char *args);

typedef struct {
    char *name;
    char *description;
    ToolFunc func;
} Tool;

Tool tool_registry[] = {
    {"shell", "Execute shell command", run_shell_command},
    // 将来可以加更多工具，如 "read_file"
};
```

### 3.3 解析结构化输出
修改 `llm_client.c`，支持解析 `tool_calls` 字段。
*   如果 LLM 返回普通文本 -> 直接打印。
*   如果 LLM 返回 `tool_calls` -> 提取 `function.name` 和 `function.arguments`。

---

## 🔄 第四阶段：构建 ReAct 循环智能体 (核心篇)

**目标**: 实现“思考-行动-观察”循环。Agent 能拆解复杂任务（如“查看当前目录并创建一个文件”）。
**知识点**: 状态机, 循环逻辑, 内存管理。
**参考模块**: [nanobot/agent/loop.py](file:///e:/Git_Project/nanobot/nanobot/agent/loop.py)
**难度**: ⭐⭐⭐⭐
**耗时**: 1.5 周

### 4.1 引入 `src/core/memory.c`
我们需要记住之前的对话，否则 Agent 会“失忆”。
*   实现一个 `Message` 链表，存储 `User`, `Assistant`, `Tool` 类型的消息。

### 4.2 实现主循环 (`src/core/agent.c`)
```c
void agent_run(char *task) {
    add_user_message(memory, task);
    
    while (1) {
        // 1. 思考 (Think)
        char *response = llm_chat(memory); 
        
        // 2. 决策 (Decide)
        if (has_tool_call(response)) {
            // 3. 行动 (Act)
            char *tool_name = get_tool_name(response);
            char *args = get_tool_args(response);
            char *result = call_tool(tool_name, args);
            
            // 4. 观察 (Observe)
            add_tool_message(memory, result);
        } else {
            // 任务结束，输出最终结果
            printf("Agent: %s\n", response);
            break; 
        }
    }
}
```

---

## 📡 第五阶段：多渠道接入与即时通讯 (扩展篇)

**目标**: 让 Agent 不再局限于终端，而是通过 Telegram/Discord 随时随地为你服务。
**知识点**: Webhook, Long Polling, 多线程/IO多路复用。
**参考模块**: [nanobot/channels/](file:///e:/Git_Project/nanobot/nanobot/channels/)
**难度**: ⭐⭐⭐
**耗时**: 1 - 2 周

### 5.1 Telegram Bot 接入
*   使用 `libcurl` 实现 `getUpdates` (Long Polling) 循环。
*   当收到消息时，触发 `agent_run`。
*   将 Agent 的输出通过 `sendMessage` API 发回给用户。

### 5.2 并发处理 (Advanced)
*   为了支持多人同时聊天，需要将 `agent_run` 放入线程 (`pthread`) 中执行。
*   或者使用 `epoll` 实现异步非阻塞的事件循环 (难度较高，但性能最好)。

---

## 🏭 第六阶段：工程化部署与维护 (运维篇)

**目标**: 这是一个长期运行的服务，需要稳定性和易维护性。
**知识点**: Systemd, Makefile, 日志管理。
**难度**: ⭐⭐
**耗时**: 1 周

### 6.1 完善构建系统 (`Makefile`)
*   `make`: 编译本地版本。
*   `make deploy`: 交叉编译 -> SCP 上传 -> 重启服务 (一键发布)。

### 6.2 守护进程 (`Systemd`)
编写 `nanobot.service`，确保树莓派断电重启后 Agent 自动复活。

### 6.3 日志系统
将 `printf` 替换为写日志文件 (`/var/log/nanobot.log`)，方便排查深夜崩溃的问题。

---

## 🚀 总结

通过这六个阶段，你将完成从**网络请求** -> **函数调用** -> **智能循环** -> **多渠道服务** -> **生产级部署** 的完整蜕变。每一步都有明确的产出，既能获得即时的成就感，又能扎实地掌握 Linux 系统编程的核心技能。
