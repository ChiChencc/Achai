#ifndef CORE_AGENT_H
#define CORE_AGENT_H

#include "context.h"
#include "../network/llm_client.h"
#include "../utils/thread_pool.h"

// Agent Event Types
typedef enum {
    AGENT_EVENT_LLM_RESPONSE,
    AGENT_EVENT_TOOL_RESULT
} AgentEventType;

// Agent Event Structure
typedef struct {
    AgentEventType type;
    void* data; // LLMResponse* or char* (tool results string)
} AgentEvent;

// Agent States
typedef enum {
    AGENT_STATE_IDLE,
    AGENT_STATE_THINKING, // Waiting for LLM
    AGENT_STATE_ACTING,   // Executing tools (sync for now)
    AGENT_STATE_FINISHED
} AgentState;

// Agent Configuration
typedef struct {
    int max_steps;      // Max ReAct loops (e.g. 5)
    char* model_id;     // Model to use
} AgentConfig;

// The Agent Entity
typedef struct {
    AgentContext* context;
    AgentConfig config;
    
    // Async support
    AgentState state;
    thread_pool_t* pool;
    int notify_pipe[2]; // Pipe for worker thread to notify main loop
    
    // Current step tracking
    int current_step;

    // Reusable prompt buffer
    sds prompt_buffer;
} Agent;

// Lifecycle
Agent* agent_init(const char* model_id);
void agent_free(Agent* agent);

/**
 * @brief Handle user input (Async)
 * 
 * @param agent Agent instance
 * @param role The role of the input source
 * @param input User input
 * @return 0 on success (task submitted), -1 on error
 */
int agent_handle_input(Agent* agent, const char* role, const char* input);

/**
 * @brief Handle LLM response notification (Called from Main Loop)
 * 
 * @param agent Agent instance
 * @param is_final Output parameter to indicate if the task is finished
 * @return char* Answer content (caller must free), NULL if continuing or error
 */
char* agent_handle_completion(Agent* agent, bool* is_final);

/**
 * @brief Get the read file descriptor for the notification pipe
 */
int agent_get_notify_fd(Agent* agent);

#endif // CORE_AGENT_H
