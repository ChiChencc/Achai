#include "mocks.h"
#include "network/llm_client.h"
#include "embedding/embedding.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --- Mock Embedding ---

int embedding_init(const char* model_path) {
    (void)model_path;
    return 0;
}

void embedding_cleanup() {
}

int embedding_get_dim() {
    return 768;
}

int embedding_get(const char* text, float* embedding, int dim) {
    (void)text;
    if (!embedding || dim != 768) return -1;
    // Fill with dummy data
    for (int i = 0; i < dim; i++) {
        embedding[i] = 0.1f * (i % 10);
    }
    return 0;
}

// --- Mock LLM Client ---

static char* g_mock_llm_response = NULL;

void set_mock_llm_response(const char* response) {
    if (g_mock_llm_response) {
        free(g_mock_llm_response);
        g_mock_llm_response = NULL;
    }
    if (response) {
        g_mock_llm_response = strdup(response);
    }
}

void llm_init(const char* provider, const char* model_id) {
    (void)provider;
    (void)model_id;
}

void llm_list_providers(void) {
}

const LLMConfig* llm_get_config(void) {
    static LLMConfig config = {
        .provider = "mock",
        .api_key = "mock_key",
        .base_url = "mock_url",
        .model_id = "mock_model"
    };
    return &config;
}

LLMResponse* llm_chat(const LLMRequest* request) {
    (void)request;
    LLMResponse* resp = (LLMResponse*)malloc(sizeof(LLMResponse));
    if (!resp) return NULL;
    
    if (g_mock_llm_response) {
        resp->content = strdup(g_mock_llm_response);
        // Clear mock response after one use? Or keep it?
        // Usually keeping it is safer unless explicit reset.
        // But for sequential tests, maybe auto-clear is better?
        // Let's keep it persistent until reset for now.
    } else {
        // Check if it's a summary request (contains "Analyze the following conversation" or Chinese equivalent)
        int is_summary = 0;
        if (request->message_count > 0 && request->messages[0].content) {
            if (strstr(request->messages[0].content, "Analyze the following conversation") || 
                strstr(request->messages[0].content, "分析以下对话历史")) {
                is_summary = 1;
            }
        }
        
        if (is_summary) {
            resp->content = strdup(
                "{\n"
                "  \"summary\": \"This is a mock summary of the conversation.\",\n"
                "  \"is_important\": true,\n"
                "  \"extracted_info\": {\"topic\": \"mock_test\", \"status\": \"ok\"}\n"
                "}"
            );
        } else {
            resp->content = strdup("Mock response");
        }
    }
    
    resp->usage_input = 10;
    resp->usage_output = 10;
    return resp;
}

void llm_free_response(LLMResponse* resp) {
    if (!resp) return;
    if (resp->content) free(resp->content);
    free(resp);
}
