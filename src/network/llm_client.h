#ifndef LLM_CLIENT_H
#define LLM_CLIENT_H

#include <stddef.h>

// 配置结构体
typedef struct {
    char* provider; // volcengine, openai, etc.
    char* api_key;
    char* base_url;
    char* model_id;
} LLMConfig;

// 消息角色
typedef enum {
    ROLE_USER,
    ROLE_ASSISTANT,
    ROLE_SYSTEM
} MessageRole;

// 单条消息
typedef struct {
    MessageRole role;
    char* content;
} LLMMessage;

// 统一请求结构
typedef struct {
    LLMMessage* messages; // 消息数组
    int message_count;
    const char* model;    // 若为NULL则使用默认
    float temperature;    // 默认 0.7
} LLMRequest;

// 统一响应结构
typedef struct {
    char* content;        // 核心回复文本
    int usage_input;      // 输入 token 数
    int usage_output;     // 输出 token 数
} LLMResponse;

// 驱动接口定义
typedef struct {
    const char* name;
    // 统一接口：输入 Request，输出 Response
    // config: 全局配置（含 API Key, Base URL 等）
    // request: 本次请求参数
    LLMResponse* (*chat)(const LLMConfig* config, const LLMRequest* request);
    // 获取支持的默认模型列表 (以 NULL 结尾)
    const char** (*get_default_models)(void);
} LLMDriver;

// 初始化 LLM 客户端
// 如果 provider 或 model_id 为 NULL，则尝试从环境变量或 .env 读取
void llm_init(const char* provider, const char* model_id);

// 列出所有支持的提供商及其模型
void llm_list_providers(void);

// 获取全局配置
const LLMConfig* llm_get_config(void);

// 发送聊天请求
LLMResponse* llm_chat(const LLMRequest* request);

// 辅助函数：释放响应内存
void llm_free_response(LLMResponse* resp);

// 声明驱动
extern LLMDriver volcengine_driver;

#endif
