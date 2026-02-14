#include "llm_client.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>

// 全局配置
static LLMConfig g_config = {0};
// 当前驱动
static LLMDriver* g_driver = NULL;

// 注册的所有驱动
static LLMDriver* g_available_drivers[] = {
    &volcengine_driver,
    NULL
};

// 简单的 .env 解析器 (从 main.c 迁移过来并增强)
static char* load_env_key(const char* key) {
    FILE* fp = fopen(".env", "r");
    if (!fp) return NULL;

    char line[256];
    char* value = NULL;
    size_t key_len = strlen(key);

    while (fgets(line, sizeof(line), fp)) {
        // 去除换行符
        line[strcspn(line, "\n")] = 0;
        
        // 匹配 KEY=
        if (strncmp(line, key, key_len) == 0 && line[key_len] == '=') {
            value = strdup(line + key_len + 1);
            break;
        }
    }
    
    fclose(fp);
    return value;
}

// 获取配置值的辅助函数（优先环境变量，其次 .env）
static char* get_config_value(const char* env_key) {
    char* val = getenv(env_key);
    if (val) return strdup(val);
    return load_env_key(env_key);
}

// 辅助：将字符串转换为大写并添加 _API_KEY 后缀
// e.g., "volcengine" -> "VOLCENGINE_API_KEY"
static char* get_api_key_env_name(const char* provider) {
    size_t len = strlen(provider);
    char* env_name = malloc(len + 9); // + _API_KEY + \0
    if (!env_name) return NULL;

    for (size_t i = 0; i < len; i++) {
        env_name[i] = toupper(provider[i]);
    }
    strcpy(env_name + len, "_API_KEY");
    return env_name;
}

void llm_init(const char* provider, const char* model_id) {
    // 1. 确定 Provider
    const char* target_provider = provider;
    if (!target_provider) {
        target_provider = get_config_value("LLM_PROVIDER");
    }

    if (!target_provider) {
        // 默认 fallback
        target_provider = "volcengine";
    }

    // 2. 选择驱动
    g_driver = NULL;
    for (int i = 0; g_available_drivers[i]; i++) {
        if (strcmp(g_available_drivers[i]->name, target_provider) == 0) {
            g_driver = g_available_drivers[i];
            break;
        }
    }

    if (!g_driver) {
        fprintf(stderr, "[LLM] Error: Unknown provider '%s'\n", target_provider);
        return;
    }

    g_config.provider = strdup(target_provider);

    // 3. 加载对应的 API Key
    char* env_key_name = get_api_key_env_name(target_provider);
    if (env_key_name) {
        g_config.api_key = get_config_value(env_key_name);
        free(env_key_name);
    }
    
    // 4. 设置 Model ID
    if (model_id) {
        g_config.model_id = strdup(model_id);
    } else {
        g_config.model_id = get_config_value("LLM_MODEL_ID");
    }

    // 5. Base URL (通常由驱动硬编码，但仍尝试读取配置以备覆盖)
    g_config.base_url = get_config_value("LLM_BASE_URL");

    printf("[LLM] Initialized. Provider: %s, Model: %s\n", 
           g_driver->name, 
           g_config.model_id ? g_config.model_id : "(none)");
}

void llm_list_providers(void) {
    printf("Available LLM Providers:\n");
    for (int i = 0; g_available_drivers[i]; i++) {
        LLMDriver* drv = g_available_drivers[i];
        printf("- %s\n", drv->name);
        if (drv->get_default_models) {
            const char** models = drv->get_default_models();
            while (*models) {
                printf("    * %s\n", *models);
                models++;
            }
        }
    }
}

const LLMConfig* llm_get_config(void) {
    return &g_config;
}

LLMResponse* llm_chat(const LLMRequest* request) {
    if (!g_driver) {
        fprintf(stderr, "[LLM] Error: Driver not initialized.\n");
        return NULL;
    }

    // 自动填充 Request 中的 Model (如果为空)
    // 注意：request 是 const，我们需要构建一个新的或者让驱动层处理
    // 由于我们已经在驱动层处理了 const LLMRequest，这里我们确保全局配置传递进去
    
    // 委托给具体驱动，增加简单的重试机制
    int max_retries = 3;
    int retry_delay = 1; // 秒

    for (int i = 0; i <= max_retries; i++) {
        if (i > 0) {
            printf("[LLM] Retry attempt %d/%d in %d seconds...\n", i, max_retries, retry_delay);
            sleep(retry_delay);
            retry_delay *= 2; // 指数退避
        }

        LLMResponse* resp = g_driver->chat(&g_config, request);
        
        if (resp) {
            return resp; // 成功
        }
        
        // 如果返回 NULL，说明发生了错误（可能是网络或 API 错误）
        // 继续重试
    }

    fprintf(stderr, "[LLM] Error: Request failed after %d retries.\n", max_retries);
    return NULL;
}

void llm_free_response(LLMResponse* resp) {
    if (!resp) return;
    if (resp->content) free(resp->content);
    free(resp);
}
