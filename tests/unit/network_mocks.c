#include "network_mocks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Mock state
static char* g_next_response_content = NULL;
static int g_fail_countdown = 0;
static int g_call_count = 0;
static char* g_last_request_model = NULL;
static float g_last_request_temperature = 0.0f;

// Mock implementation of sleep to avoid waiting during tests
unsigned int mock_sleep(unsigned int s) {
    (void)s;
    return 0;
}

// Mock implementation of chat
static LLMResponse* mock_chat(const LLMConfig* config, const LLMRequest* request) {
    (void)config;
    (void)request;
    g_call_count++;

    // Store request details for verification
    if (g_last_request_model) {
        free(g_last_request_model);
        g_last_request_model = NULL;
    }
    if (request->model) {
        g_last_request_model = strdup(request->model);
    }
    g_last_request_temperature = request->temperature;

    // Simulate failure
    if (g_fail_countdown > 0) {
        g_fail_countdown--;
        return NULL; // Fail this time
    }

    // Success response
    LLMResponse* resp = (LLMResponse*)malloc(sizeof(LLMResponse));
    if (!resp) return NULL;

    if (g_next_response_content) {
        resp->content = strdup(g_next_response_content);
    } else {
        resp->content = strdup("Default Mock Response");
    }
    resp->usage_input = 10;
    resp->usage_output = 20;

    return resp;
}

// Mock implementation of get_default_models
static const char* g_mock_models[] = {"mock-model-v1", "mock-model-v2", NULL};

static const char** mock_get_default_models(void) {
    return (const char**)g_mock_models;
}

// The mock driver definition
LLMDriver volcengine_driver = {
    .name = "volcengine",
    .chat = mock_chat,
    .get_default_models = mock_get_default_models
};

// Control functions implementation
void mock_set_next_response_content(const char* content) {
    if (g_next_response_content) {
        free(g_next_response_content);
    }
    if (content) {
        g_next_response_content = strdup(content);
    } else {
        g_next_response_content = NULL;
    }
}

void mock_set_fail_next_n_calls(int n) {
    g_fail_countdown = n;
}

int mock_get_call_count(void) {
    return g_call_count;
}

const char* mock_get_last_request_model(void) {
    return g_last_request_model;
}

float mock_get_last_request_temperature(void) {
    return g_last_request_temperature;
}

void mock_reset(void) {
    if (g_next_response_content) {
        free(g_next_response_content);
        g_next_response_content = NULL;
    }
    if (g_last_request_model) {
        free(g_last_request_model);
        g_last_request_model = NULL;
    }
    g_fail_countdown = 0;
    g_call_count = 0;
    g_last_request_temperature = 0.0f;
}
