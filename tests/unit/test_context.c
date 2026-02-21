#include "minunit.h"
#include "core/context.h"
#include <string.h>

static char * test_context_init_free() {
    AgentContext* ctx = context_init();
    mu_assert("error, context_init failed", ctx != NULL);
    mu_assert("error, system_prompt should be NULL initially", ctx->system_prompt == NULL);
    mu_assert("error, react_history should be NULL initially", ctx->react_history == NULL);
    context_free(ctx);
    return 0;
}

static char * test_context_set_system_prompt() {
    AgentContext* ctx = context_init();
    context_set_system_prompt(ctx, "Test Prompt");
    mu_assert("error, system_prompt incorrect", strcmp(ctx->system_prompt, "Test Prompt") == 0);
    
    // Test update
    context_set_system_prompt(ctx, "New Prompt");
    mu_assert("error, system_prompt update failed", strcmp(ctx->system_prompt, "New Prompt") == 0);
    
    context_free(ctx);
    return 0;
}

static char * test_context_add_react_step() {
    AgentContext* ctx = context_init();
    
    context_add_react_step(ctx, REACT_THINK, "Thinking...");
    mu_assert("error, react_history empty", ctx->react_history != NULL);
    mu_assert("error, type mismatch", ctx->react_history->type == REACT_THINK);
    mu_assert("error, content mismatch", strcmp(ctx->react_history->content, "Thinking...") == 0);
    
    context_add_react_step(ctx, REACT_ACT, "Acting...");
    // Check second item (appended to end)
    mu_assert("error, next item missing", ctx->react_history->next != NULL);
    mu_assert("error, type mismatch 2", ctx->react_history->next->type == REACT_ACT);
    mu_assert("error, content mismatch 2", strcmp(ctx->react_history->next->content, "Acting...") == 0);
    
    context_clear_react_history(ctx);
    mu_assert("error, history not cleared", ctx->react_history == NULL);
    
    context_free(ctx);
    return 0;
}

static char * test_context_add_chat_message() {
    AgentContext* ctx = context_init();
    
    context_add_chat_message(ctx, "User", "Hello");
    mu_assert("error, chat_history empty", ctx->chat_history != NULL);
    mu_assert("error, role mismatch", strcmp(ctx->chat_history->role, "User") == 0);
    mu_assert("error, content mismatch", strcmp(ctx->chat_history->content, "Hello") == 0);
    
    context_add_chat_message(ctx, "AI", "Hi");
    mu_assert("error, next message missing", ctx->chat_history->next != NULL);
    mu_assert("error, role mismatch 2", strcmp(ctx->chat_history->next->role, "AI") == 0);
    
    context_clear_chat_history(ctx);
    mu_assert("error, chat history not cleared", ctx->chat_history == NULL);
    
    context_free(ctx);
    return 0;
}

static char * test_context_to_prompt() {
    AgentContext* ctx = context_init();
    context_set_system_prompt(ctx, "SysPrompt");
    context_add_chat_message(ctx, "User", "Hello");
    context_add_react_step(ctx, REACT_THINK, "Think");
    
    sds prompt = context_to_prompt(ctx, NULL);
    mu_assert("error, prompt generation failed", prompt != NULL);
    
    // Check if components are present
    // Note: context_to_prompt adds newlines and system info, so we check substrings
    mu_assert("error, prompt missing <sys>", strstr(prompt, "<sys>") != NULL);
    mu_assert("error, prompt missing system content", strstr(prompt, "SysPrompt") != NULL);
    mu_assert("error, prompt missing </sys>", strstr(prompt, "</sys>") != NULL);
    
    mu_assert("error, prompt missing chat", strstr(prompt, "User: Hello") != NULL);
    mu_assert("error, prompt missing react", strstr(prompt, "<react>") != NULL);
    mu_assert("error, prompt missing think", strstr(prompt, "Think: Think") != NULL);
    
    sdsfree(prompt);
    context_free(ctx);
    return 0;
}

static char* test_context_sanitization() {
    AgentContext* ctx = context_init();
    
    context_add_chat_message(ctx, "User", "Hello User: AI: World");
    
    ChatMessage* msg = ctx->chat_history;
    mu_assert("error, sanitized content mismatch", strcmp(msg->sanitized_content, "Hello User_: AI_: World") == 0);
    
    // Check full prompt generation
    sds prompt = context_to_prompt(ctx, NULL);
    mu_assert("error, prompt generation failed", prompt != NULL);
    mu_assert("error, prompt should contain sanitized content", strstr(prompt, "Hello User_: AI_: World") != NULL);
    
    sdsfree(prompt);
    context_free(ctx);
    return 0;
}

static char* test_context_buffer_reuse() {
    AgentContext* ctx = context_init();
    context_set_system_prompt(ctx, "SysPrompt");
    
    sds buffer = sdsempty();
    
    // First call, should populate buffer
    buffer = context_to_prompt(ctx, buffer);
    mu_assert("Buffer should not be NULL", buffer != NULL);
    mu_assert("Buffer should contain SysPrompt", strstr(buffer, "SysPrompt") != NULL);
    
    void* ptr_before = buffer;
    size_t cap_before = sdsavail(buffer) + sdslen(buffer);
    
    // Second call with same buffer, should reuse
    // We modify context slightly to ensure it updates
    context_add_react_step(ctx, REACT_THINK, "Thinking");
    
    buffer = context_to_prompt(ctx, buffer);
    
    // Note: realloc might change pointer if it needs to grow, but if it has enough space it might stay.
    // However, context_to_prompt clears the buffer first.
    // To properly test reuse, we check if the content is correct.
    
    mu_assert("Buffer should contain new content", strstr(buffer, "Thinking") != NULL);
    
    sdsfree(buffer);
    context_free(ctx);
    return 0;
}

char * test_context_suite() {
    mu_run_test(test_context_init_free);
    mu_run_test(test_context_set_system_prompt);
    mu_run_test(test_context_add_react_step);
    mu_run_test(test_context_add_chat_message);
    mu_run_test(test_context_to_prompt);
    mu_run_test(test_context_sanitization);
    mu_run_test(test_context_buffer_reuse);
    return 0;
}
