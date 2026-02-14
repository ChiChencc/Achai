#include "../llm_client.h"
#include "../../utils/cJSON.h"
#include "../../utils/logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

  // 2. Write payload to temp file
  char tmp_path[] = "/tmp/agent_req_XXXXXX";
  int fd = mkstemp(tmp_path);
  if (fd == -1) {
      free(payload);
      return NULL;
  }
  
  if (write(fd, payload, strlen(payload)) < 0) {
    free(payload);
    close(fd);
    unlink(tmp_path);
    return NULL;
  }
  
  // payload is freed here, but we already logged it
  free(payload); 
  close(fd);

  // ... (curl command building) ...

  // 3. Build curl command
  size_t cmd_len = strlen(final_api_key) + strlen(tmp_path) + strlen(final_base_url) + 512;
  char* cmd = (char*)malloc(cmd_len);
  if (!cmd) {
    unlink(tmp_path);
    return NULL;
  }
  
  snprintf(cmd, cmd_len, 
    "curl -s -X POST \"%s\" "
    "-H \"Authorization: Bearer %s\" "
    "-H \"Content-Type: application/json\" "
    "-d @%s", 
    final_base_url, final_api_key, tmp_path);

  LOG_D("[Volcengine] Executing CURL: %s", cmd);

  // 4. Execute via popen
  FILE* fp = popen(cmd, "r");
  free(cmd);
  if (!fp) {
    unlink(tmp_path);
    return NULL;
  }

  // 5. Read response
  size_t cap = 4096;
  size_t len = 0;
  char* resp = (char*)malloc(cap);
  // ... (response reading loop) ...
  if (!resp) {
    pclose(fp);
    unlink(tmp_path);
    return NULL;
  }
  resp[0] = '\0';

  char buf[1024];
  while (fgets(buf, sizeof(buf), fp)) {
    size_t chunk_len = strlen(buf);
    while (len + chunk_len >= cap) {
      cap *= 2;
      char* new_resp = (char*)realloc(resp, cap);
      if (!new_resp) {
        free(resp);
        pclose(fp);
        unlink(tmp_path);
        return NULL;
      }
      resp = new_resp;
    }
    strcpy(resp + len, buf);
    len += chunk_len;
  }

  pclose(fp);
  unlink(tmp_path);
  
  // Log Raw Response
  LOG_D("[Volcengine] Raw Response:\n%s", resp);

  // 6. Parse response
  LLMResponse* result = parse_response_json(resp);
  free(resp);
  
  return result;
}


LLMDriver volcengine_driver = {
    .name = "volcengine",
    .chat = volcengine_chat,
    .get_default_models = volcengine_get_models
};
