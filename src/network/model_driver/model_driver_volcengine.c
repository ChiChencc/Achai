#include "../llm_client.h"
#include "../../utils/cJSON.h"
#include "../../utils/logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>

// 默认火山引擎配置
#define DEFAULT_BASE_URL "https://ark.cn-beijing.volces.com/api/v3/chat/completions" // 注意：标准的 chat completion 路径

// 支持的模型列表
static const char* g_volcengine_models[] = {
    "doubao-seed-1-8-251228",
    "doubao-seed-1-6-251015",
    "doubao-1-5-pro-32k-250115",
    "deepseek-v3-2-251201",
    NULL
};

static const char** volcengine_get_models(void) {
    return g_volcengine_models;
}

static char* build_payload_json(const LLMRequest* request) {
    cJSON* root = cJSON_CreateObject();
    if (!root) return NULL;

    // 1. Model
    if (request->model) {
        cJSON_AddStringToObject(root, "model", request->model);
    } else {
        // Fallback to default model if not specified
        const char* default_model = g_volcengine_models[0];
        cJSON_AddStringToObject(root, "model", default_model);
    }

    // 2. Messages
    cJSON* messages_arr = cJSON_CreateArray();
    cJSON_AddItemToObject(root, "messages", messages_arr);

    for (int i = 0; i < request->message_count; i++) {
        cJSON* msg_obj = cJSON_CreateObject();
        cJSON_AddItemToArray(messages_arr, msg_obj);

        const char* role_str = "user";
        switch (request->messages[i].role) {
            case ROLE_SYSTEM: role_str = "system"; break;
            case ROLE_ASSISTANT: role_str = "assistant"; break;
            default: role_str = "user"; break;
        }
        cJSON_AddStringToObject(msg_obj, "role", role_str);
        cJSON_AddStringToObject(msg_obj, "content", request->messages[i].content);
    }

    // 3. Parameters (temperature, stream, etc.)
    // 火山引擎目前默认 false，如需流式未来扩展
    cJSON_AddBoolToObject(root, "stream", 0); 
    if (request->temperature > 0) {
        cJSON_AddNumberToObject(root, "temperature", request->temperature);
    }

    char* payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return payload;
}

static LLMResponse* parse_response_json(const char* raw_response) {
    cJSON* root = cJSON_Parse(raw_response);
    if (!root) return NULL;

    LLMResponse* response = (LLMResponse*)calloc(1, sizeof(LLMResponse));
    if (!response) {
        cJSON_Delete(root);
        return NULL;
    }

    // 1. Check Error
    cJSON* error = cJSON_GetObjectItem(root, "error");
    if (error) {
        cJSON* msg = cJSON_GetObjectItem(error, "message");
        if (cJSON_IsString(msg)) {
            LOG_E("[Volcengine] API Error: %s", msg->valuestring);
        }
        cJSON_Delete(root);
        free(response);
        return NULL;
    }

    // 2. Extract Content: choices[0].message.content
    cJSON* choices = cJSON_GetObjectItem(root, "choices");
    if (cJSON_IsArray(choices)) {
        cJSON* first_choice = cJSON_GetArrayItem(choices, 0);
        if (first_choice) {
            cJSON* message = cJSON_GetObjectItem(first_choice, "message");
            if (message) {
                cJSON* content = cJSON_GetObjectItem(message, "content");
                if (cJSON_IsString(content)) {
                    response->content = strdup(content->valuestring);
                }
            }
        }
    }

    // 3. Extract Usage
    cJSON* usage = cJSON_GetObjectItem(root, "usage");
    if (usage) {
        cJSON* prompt_tokens = cJSON_GetObjectItem(usage, "prompt_tokens");
        cJSON* completion_tokens = cJSON_GetObjectItem(usage, "completion_tokens");
        
        if (cJSON_IsNumber(prompt_tokens)) response->usage_input = prompt_tokens->valueint;
        if (cJSON_IsNumber(completion_tokens)) response->usage_output = completion_tokens->valueint;
    }

    cJSON_Delete(root);
    return response;
}

// Struct for curl response
struct MemoryStruct {
    char *memory;
    size_t size;
};

static size_t WriteMemoryCallback(void *contents, size_t size, size_t nmemb, void *userp) {
    size_t realsize = size * nmemb;
    struct MemoryStruct *mem = (struct MemoryStruct *)userp;

    char *ptr = realloc(mem->memory, mem->size + realsize + 1);
    if(!ptr) {
        /* out of memory! */
        LOG_E("not enough memory (realloc returned NULL)");
        return 0;
    }

    mem->memory = ptr;
    memcpy(&(mem->memory[mem->size]), contents, realsize);
    mem->size += realsize;
    mem->memory[mem->size] = 0;

    return realsize;
}

static LLMResponse* volcengine_chat(const LLMConfig* config, const LLMRequest* request) {
    // 参数校验
    const char* final_api_key = config->api_key;
    const char* final_base_url = config->base_url ? config->base_url : DEFAULT_BASE_URL;
    
    if (!final_api_key) {
        LOG_E("[Volcengine] Missing API Key");
        return NULL;
    }

    // 1. Build Payload
    char* payload = build_payload_json(request);
    if (!payload) return NULL;

    // Log Request Payload
    LOG_D("[Volcengine] Request Payload:\n%s", payload);

    CURL *curl;
    CURLcode res;
    struct MemoryStruct chunk;

    chunk.memory = malloc(1);  /* will be grown as needed by the realloc above */ 
    chunk.size = 0;    /* no data at this point */ 

    curl_global_init(CURL_GLOBAL_ALL);
    curl = curl_easy_init();
    LLMResponse* result = NULL;

    if(curl) {
        struct curl_slist *headers = NULL;
        char auth_header[256];
        snprintf(auth_header, sizeof(auth_header), "Authorization: Bearer %s", final_api_key);

        headers = curl_slist_append(headers, "Content-Type: application/json");
        headers = curl_slist_append(headers, auth_header);

        curl_easy_setopt(curl, CURLOPT_URL, final_base_url);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteMemoryCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "libcurl-agent/1.0");

        LOG_D("[Volcengine] Executing CURL request to %s", final_base_url);

        res = curl_easy_perform(curl);

        if(res != CURLE_OK) {
            LOG_E("curl_easy_perform() failed: %s", curl_easy_strerror(res));
        } else {
            LOG_D("[Volcengine] Raw Response (%lu bytes):\n%s", (unsigned long)chunk.size, chunk.memory);
            result = parse_response_json(chunk.memory);
        }

        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
    }

    cJSON_free(payload);
    free(chunk.memory);
    curl_global_cleanup();
    
    return result;
}


LLMDriver volcengine_driver = {
    .name = "volcengine",
    .chat = volcengine_chat,
    .get_default_models = volcengine_get_models
};
