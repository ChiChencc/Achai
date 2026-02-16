#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include "context.h"

#include "../utils/logger.h"

// --- Initialization & Cleanup ---

AgentContext* context_init(void) {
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

    // Free ReAct history
    ReActItem* react = ctx->react_history;
    while (react) {
        ReActItem* next = react->next;
        if (react->content) free(react->content);
        free(react);
        react = next;
    }

    // Free Chat history
    ChatMessage* chat = ctx->chat_history;
    while (chat) {
        ChatMessage* next = chat->next;
        if (chat->role) free(chat->role);
        if (chat->content) free(chat->content);
        free(chat);
        chat = next;
    }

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

    ReActItem* item = (ReActItem*)malloc(sizeof(ReActItem));
    if (!item) return;

    item->type = type;
    item->content = strdup(content);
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
        if (react->content) free(react->content);
        free(react);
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

// --- Chat History Management ---

void context_add_chat_message(AgentContext* ctx, const char* role, const char* content) {
    if (!ctx || !role || !content) return;

    ChatMessage* msg = (ChatMessage*)malloc(sizeof(ChatMessage));
    if (!msg) return;

    msg->role = strdup(role);
    msg->content = strdup(content);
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
        if (chat->role) free(chat->role);
        if (chat->content) free(chat->content);
        free(chat);
        chat = next;
    }
    ctx->chat_history = NULL;
}

// --- Serialization ---

// Helper to append string with reallocation
static void append_str(char** dest, size_t* size, const char* src) {
    if (!src) return;
    size_t src_len = strlen(src);
    size_t current_len = *dest ? strlen(*dest) : 0;
    size_t new_size = current_len + src_len + 1;

    // Simple realloc strategy (can be optimized)
    char* new_dest = (char*)realloc(*dest, new_size);
    if (new_dest) {
        *dest = new_dest;
        if (current_len == 0) (*dest)[0] = '\0'; // Initialize if new
        strcat(*dest, src);
        *size = new_size;
    }
}

char* context_to_prompt(const AgentContext* ctx) {
    if (!ctx) return NULL;

    char* prompt = NULL;
    size_t size = 0;

    // 1. <sys>
    if (ctx->system_prompt) {
        append_str(&prompt, &size, "<sys>\n");
        append_str(&prompt, &size, ctx->system_prompt);
        
        // Inject Current Time and Weekday
        time_t now = time(NULL);
        struct tm* tm_now = localtime(&now);
        char time_buf[128];
        const char* weekdays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        
        strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_now);
        
        char context_info[256];
        snprintf(context_info, sizeof(context_info), "\n\n[System Info]\nCurrent Time: %s\nCurrent Weekday: %s\n", 
                 time_buf, weekdays[tm_now->tm_wday]);
        
        append_str(&prompt, &size, context_info);
        
        append_str(&prompt, &size, "\n</sys>\n\n");
    }

    // 2. <chat>
    if (ctx->chat_history) {
        append_str(&prompt, &size, "<chat>\n");
        ChatMessage* msg = ctx->chat_history;
        while (msg) {
            append_str(&prompt, &size, msg->role);
            append_str(&prompt, &size, ": ");
            append_str(&prompt, &size, msg->content);
            append_str(&prompt, &size, "\n");
            msg = msg->next;
        }
        append_str(&prompt, &size, "</chat>\n\n");
    }

    // 1.5 <task>
    append_str(&prompt, &size, "<task>\n");
    if (ctx->task_status) {
        append_str(&prompt, &size, ctx->task_status);
    } else {
        // Initial state hint
        append_str(&prompt, &size, "(No tasks yet. Please decompose the user request into tasks here.)");
    }
    append_str(&prompt, &size, "\n</task>\n\n");

    // 2. <skill_list>
    if (ctx->skill_list_json) {
        append_str(&prompt, &size, "<skill_list>\n");
        append_str(&prompt, &size, ctx->skill_list_json);
        append_str(&prompt, &size, "\n</skill_list>\n\n");
    }

    // 3. <skill>
    if (ctx->loaded_skills_json) {
        LOG_D("Appending <skill> section to prompt");
        append_str(&prompt, &size, "<skill>\n");
        append_str(&prompt, &size, ctx->loaded_skills_json);
        append_str(&prompt, &size, "\n</skill>\n\n");
    } else {
        LOG_D("Skipping <skill> section (loaded_skills_json is NULL)");
    }

    // 4. <tool_list>
    if (ctx->tool_list_json) {
        append_str(&prompt, &size, "<tool_list>\n");
        append_str(&prompt, &size, ctx->tool_list_json);
        append_str(&prompt, &size, "\n</tool_list>\n\n");
    }

    // 5. <act_result>
    if (ctx->last_tool_result) {
        append_str(&prompt, &size, "<act_result>\n");
        append_str(&prompt, &size, ctx->last_tool_result);
        append_str(&prompt, &size, "\n</act_result>\n\n");
    }

    // 7. <react>
    if (ctx->react_history) {
        append_str(&prompt, &size, "<react>\n");
        
        // Add step info header
        if (ctx->max_steps > 0) {
            char step_info[64];
            snprintf(step_info, sizeof(step_info), "Current Step: %d / %d\n\n", ctx->current_step, ctx->max_steps);
            append_str(&prompt, &size, step_info);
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
                append_str(&prompt, &size, type_str);
                append_str(&prompt, &size, ": ");
            }
            
            append_str(&prompt, &size, item->content);
            append_str(&prompt, &size, "\n");
            
            if (item->type == REACT_OBSERVE) {
                append_str(&prompt, &size, "---\n");
            }
            
            item = item->next;
        }
        append_str(&prompt, &size, "</react>\n");
    }

    return prompt;
}
