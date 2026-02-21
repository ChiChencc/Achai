#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <pthread.h>
#include "context.h"
#include "utils/sds.h"
#include "utils/mempool.h"
#include "utils/strpool.h"

#include "../utils/logger.h"

static MemPool react_pool;
static MemPool chat_pool;
static pthread_once_t pool_init_once = PTHREAD_ONCE_INIT;

static void init_context_pools(void) {
    // Initialize pools with chunk capacity of 256
    mempool_init(&react_pool, sizeof(ReActItem), 256);
    mempool_init(&chat_pool, sizeof(ChatMessage), 256);
    strpool_init(1024); // Init string pool with capacity for 1024 short strings
    LOG_I("Context memory pools and string pool initialized");
}

// --- Initialization & Cleanup ---

AgentContext* context_init(void) {
    pthread_once(&pool_init_once, init_context_pools);

    AgentContext* ctx = (AgentContext*)malloc(sizeof(AgentContext));
    if (ctx) {
        ctx->system_prompt = NULL;
        ctx->skill_list_json = NULL;
        ctx->loaded_skills_json = NULL;
        ctx->tool_list_json = NULL;
        ctx->task_status = NULL;
        ctx->react_history = NULL;
        ctx->last_tool_result = NULL;
        ctx->chat_history = NULL;
    }
    return ctx;
}

void context_free(AgentContext* ctx) {
    if (!ctx) return;

    if (ctx->system_prompt) free(ctx->system_prompt);
    if (ctx->skill_list_json) free(ctx->skill_list_json);
    if (ctx->loaded_skills_json) free(ctx->loaded_skills_json);
    if (ctx->tool_list_json) free(ctx->tool_list_json);
    if (ctx->last_tool_result) free(ctx->last_tool_result);
    if (ctx->task_status) free(ctx->task_status);

    context_clear_react_history(ctx);
    context_clear_chat_history(ctx);

    free(ctx);
}

// --- System Prompt Management ---

void context_set_system_prompt(AgentContext* ctx, const char* prompt) {
    if (!ctx) return;
    if (ctx->system_prompt) free(ctx->system_prompt);
    ctx->system_prompt = prompt ? strdup(prompt) : NULL;
}

// --- Skill & Tool List Management ---

void context_set_skill_list(AgentContext* ctx, const char* json) {
    if (!ctx) return;
    if (ctx->skill_list_json) free(ctx->skill_list_json);
    ctx->skill_list_json = json ? strdup(json) : NULL;
}

void context_set_loaded_skills(AgentContext* ctx, const char* json) {
    if (!ctx) return;
    if (ctx->loaded_skills_json) free(ctx->loaded_skills_json);
    ctx->loaded_skills_json = json ? strdup(json) : NULL;
    LOG_D("Context loaded skills set to: %s", ctx->loaded_skills_json ? ctx->loaded_skills_json : "NULL");
}

void context_set_tool_list(AgentContext* ctx, const char* json) {
    if (!ctx) return;
    if (ctx->tool_list_json) free(ctx->tool_list_json);
    ctx->tool_list_json = json ? strdup(json) : NULL;
}

void context_set_step_info(AgentContext* ctx, int current, int max) {
    if (!ctx) return;
    ctx->current_step = current;
    ctx->max_steps = max;
}

// --- ReAct History Management ---

void context_add_react_step(AgentContext* ctx, ReActItemType type, const char* content) {
    if (!ctx || !content) return;

    ReActItem* item = (ReActItem*)mempool_alloc(&react_pool);
    if (!item) return;

    item->type = type;
    item->content = strpool_alloc(content); // Use string pool
    item->next = NULL;

    // Add to tail
    if (!ctx->react_history) {
        ctx->react_history = item;
    } else {
        ReActItem* curr = ctx->react_history;
        while (curr->next) curr = curr->next;
        curr->next = item;
    }
}

void context_clear_react_history(AgentContext* ctx) {
    if (!ctx) return;
    ReActItem* react = ctx->react_history;
    while (react) {
        ReActItem* next = react->next;
        if (react->content) strpool_free(react->content); // Free from pool
        mempool_free(&react_pool, react);
        react = next;
    }
    ctx->react_history = NULL;
}

// --- Tool Result Management ---

void context_set_tool_result(AgentContext* ctx, const char* json_result) {
    if (!ctx) return;
    if (ctx->last_tool_result) free(ctx->last_tool_result);
    ctx->last_tool_result = json_result ? strdup(json_result) : NULL;
}

// --- Task Status Management ---

void context_set_task_status(AgentContext* ctx, const char* status) {
    if (!ctx) return;
    if (ctx->task_status) free(ctx->task_status);
    ctx->task_status = status ? strdup(status) : NULL;
}

// --- Helper ---

static char* sanitize_chat_content(const char* content) {
    if (!content) return NULL;

    // Simple strategy: Replace "User:" with "User_:" and "AI:" with "AI_:"
    sds safe_content = sdsempty();
    const char* p = content;
    const char* next_user = strstr(p, "User:");
    const char* next_ai = strstr(p, "AI:");

    while (*p) {
        if (p == next_user) {
            safe_content = sdscat(safe_content, "User_:");
            p += 5;
            next_user = strstr(p, "User:");
            if (next_ai && next_ai < p) next_ai = strstr(p, "AI:");
        } else if (p == next_ai) {
            safe_content = sdscat(safe_content, "AI_:");
            p += 3;
            next_ai = strstr(p, "AI:");
            if (next_user && next_user < p) next_user = strstr(p, "User:");
        } else {
            safe_content = sdscatlen(safe_content, p, 1);
            p++;
        }
    }

    // Convert sds to standard C string
    char* result = strdup(safe_content);
    sdsfree(safe_content);
    return result;
}

// --- Chat History Management ---

void context_add_chat_message(AgentContext* ctx, const char* role, const char* content) {
    if (!ctx || !role || !content) return;

    ChatMessage* msg = (ChatMessage*)mempool_alloc(&chat_pool);
    if (!msg) return;

    msg->role = strpool_alloc(role); // Use string pool for role (always short)
    msg->content = strpool_alloc(content); // Try string pool for content
    msg->sanitized_content = sanitize_chat_content(content); // This one is SDS->dup, might be long, keep heap for now or optimize later
    msg->next = NULL;

    // Add to tail
    if (!ctx->chat_history) {
        ctx->chat_history = msg;
    } else {
        ChatMessage* curr = ctx->chat_history;
        while (curr->next) curr = curr->next;
        curr->next = msg;
    }
}

void context_clear_chat_history(AgentContext* ctx) {
    if (!ctx) return;
    ChatMessage* chat = ctx->chat_history;
    while (chat) {
        ChatMessage* next = chat->next;
        if (chat->role) strpool_free(chat->role);
        if (chat->content) strpool_free(chat->content);
        if (chat->sanitized_content) free(chat->sanitized_content);
        mempool_free(&chat_pool, chat);
        chat = next;
    }
    ctx->chat_history = NULL;
}

// --- Serialization ---

sds context_to_prompt(const AgentContext* ctx, sds buffer) {
    if (!ctx) return NULL;

    sds prompt = buffer ? buffer : sdsempty();
    sdsclear(prompt);

    // 1. <sys>
    if (ctx->system_prompt) {
        prompt = sdscat(prompt, "<sys>\n");
        prompt = sdscat(prompt, ctx->system_prompt);
        
        // Inject Current Time and Weekday
        time_t now = time(NULL);
        struct tm* tm_now = localtime(&now);
        char time_buf[128];
        const char* weekdays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        
        strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_now);
        
        prompt = sdscatprintf(prompt, "\n\n[System Info]\nCurrent Time: %s\nCurrent Weekday: %s\n", 
                 time_buf, weekdays[tm_now->tm_wday]);
        
        prompt = sdscat(prompt, "\n</sys>\n\n");
    }

    // 2. <chat>
    if (ctx->chat_history) {
        prompt = sdscat(prompt, "<chat>\n");
        ChatMessage* msg = ctx->chat_history;
        while (msg) {
            prompt = sdscat(prompt, msg->role);
            prompt = sdscat(prompt, ": ");
            
            if (msg->sanitized_content) {
                prompt = sdscat(prompt, msg->sanitized_content);
            } else {
                prompt = sdscat(prompt, msg->content);
            }
            
            prompt = sdscat(prompt, "\n\n");
            msg = msg->next;
        }
        prompt = sdscat(prompt, "</chat>\n\n");
    }

    // 1.5 <task>
    prompt = sdscat(prompt, "<task>\n");
    if (ctx->task_status) {
        prompt = sdscat(prompt, ctx->task_status);
    } else {
        // Initial state hint
        prompt = sdscat(prompt, "(No tasks yet. Please decompose the user request into tasks here.)");
    }
    prompt = sdscat(prompt, "\n</task>\n\n");

    // 2. <skill_list>
    if (ctx->skill_list_json) {
        prompt = sdscat(prompt, "<skill_list>\n");
        prompt = sdscat(prompt, ctx->skill_list_json);
        prompt = sdscat(prompt, "\n</skill_list>\n\n");
    }

    // 3. <skill>
    if (ctx->loaded_skills_json) {
        LOG_D("Appending <skill> section to prompt");
        prompt = sdscat(prompt, "<skill>\n");
        prompt = sdscat(prompt, ctx->loaded_skills_json);
        prompt = sdscat(prompt, "\n</skill>\n\n");
    } else {
        LOG_D("Skipping <skill> section (loaded_skills_json is NULL)");
    }

    // 4. <tool_list>
    if (ctx->tool_list_json) {
        prompt = sdscat(prompt, "<tool_list>\n");
        prompt = sdscat(prompt, ctx->tool_list_json);
        prompt = sdscat(prompt, "\n</tool_list>\n\n");
    }

    // 5. <act_result>
    if (ctx->last_tool_result) {
        prompt = sdscat(prompt, "<act_result>\n");
        prompt = sdscat(prompt, ctx->last_tool_result);
        prompt = sdscat(prompt, "\n</act_result>\n\n");
    }

    // 7. <react>
    if (ctx->react_history) {
        prompt = sdscat(prompt, "<react>\n");
        
        // Add step info header
        if (ctx->max_steps > 0) {
            prompt = sdscatprintf(prompt, "Current Step: %d / %d\n\n", ctx->current_step, ctx->max_steps);
        }

        ReActItem* item = ctx->react_history;
        
        while (item) {
            const char* type_str = "Unknown";
            switch (item->type) {
                case REACT_THINK: type_str = "Think"; break;
                case REACT_ACT: type_str = "Act"; break;
                case REACT_OBSERVE: type_str = "Observe"; break;
                case REACT_TASK: type_str = "Task"; break;
            }
            // If the content already starts with the label (e.g. "Think:"), skip adding the label again.
            // This handles the case where we store the raw LLM output which includes "Think: ... Act: ..."
            // We check for "Think:", "Act:", "Observe:" at the start of content (case insensitive or sensitive).
            
            bool has_label = false;
            if (strncmp(item->content, "Think:", 6) == 0 || strncmp(item->content, "Act:", 4) == 0 || strncmp(item->content, "Observe:", 8) == 0 || strncmp(item->content, "Task:", 5) == 0) {
                has_label = true;
            }

            if (!has_label) {
                prompt = sdscat(prompt, type_str);
                prompt = sdscat(prompt, ": ");
            }
            
            prompt = sdscat(prompt, item->content);
            prompt = sdscat(prompt, "\n");
            
            if (item->type == REACT_OBSERVE) {
                prompt = sdscat(prompt, "---\n");
            }
            
            item = item->next;
        }
        prompt = sdscat(prompt, "</react>\n");
    }

    return prompt;
}
