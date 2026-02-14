#ifndef CORE_AGENT_H
#define CORE_AGENT_H

#include "context.h"
#include "../network/llm_client.h"

// Agent Configuration
typedef struct {
    int max_steps;      // Max ReAct loops (e.g. 5)
    char* model_id;     // Model to use
} AgentConfig;

// The Agent Entity
typedef struct {
    AgentContext* context;
    AgentConfig config;
} Agent;

// Lifecycle
Agent* agent_init(const char* model_id);
void agent_free(Agent* agent);

// Main ReAct Loop
// Returns final response string (caller must free)
char* agent_run(Agent* agent, const char* user_input);

#endif // CORE_AGENT_H
