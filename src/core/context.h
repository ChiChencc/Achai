#ifndef CORE_CONTEXT_H
#define CORE_CONTEXT_H

#include <stddef.h>
#include <stdbool.h>
#include "utils/sds.h"

// ReAct Step Types
typedef enum {
    REACT_THINK,
    REACT_ACT,
    REACT_OBSERVE,
    REACT_TASK
} ReActItemType;

// Linked List for ReAct History (Think -> Act -> Observe)
typedef struct ReActItem {
    ReActItemType type;
    char* content;
    struct ReActItem* next;
} ReActItem;

// Linked List for Chat History
typedef struct ChatMessage {
    char* role;    // "User" or "AI"
    char* content;
    char* sanitized_content; // Pre-sanitized content to avoid reallocation
    struct ChatMessage* next;
} ChatMessage;

// Main Agent Context Structure
typedef struct {
    char* system_prompt;          // <sys>
    
    // New fields for structured context
    char* skill_list_json;        // <skill_list> (JSON)
    char* loaded_skills_json;     // <skill> (JSON)
    char* tool_list_json;         // <tool_list> (JSON)
    char* task_status;            // <task> (Markdown List)
    
    ReActItem* react_history;     // <react>
    char* last_tool_result;       // <tool_result> (JSON Array)
    ChatMessage* chat_history;    // <chat>
    
    // Step Tracking
    int current_step;             // Current ReAct loop step (1-based)
    int max_steps;                // Maximum allowed steps
} AgentContext;

// Initialization & Cleanup
AgentContext* context_init(void);
void context_free(AgentContext* ctx);

// Step Management
void context_set_step_info(AgentContext* ctx, int current, int max);

// System Prompt Management
void context_set_system_prompt(AgentContext* ctx, const char* prompt);

// Skill & Tool List Management (Mock/Static for now)
void context_set_skill_list(AgentContext* ctx, const char* json);
void context_set_loaded_skills(AgentContext* ctx, const char* json);
void context_set_tool_list(AgentContext* ctx, const char* json);

// ReAct History Management
void context_add_react_step(AgentContext* ctx, ReActItemType type, const char* content);
void context_clear_react_history(AgentContext* ctx);

// Tool Result Management
void context_set_tool_result(AgentContext* ctx, const char* json_result);

// Task Status Management
void context_set_task_status(AgentContext* ctx, const char* status);

// Chat History Management
void context_add_chat_message(AgentContext* ctx, const char* role, const char* content);
void context_clear_chat_history(AgentContext* ctx);

// Serialization (Convert to Prompt String)
// Now returns SDS directly to avoid extra copy. Caller must use sdsfree.
sds context_to_prompt(const AgentContext* ctx, sds buffer);

#endif // CORE_CONTEXT_H
