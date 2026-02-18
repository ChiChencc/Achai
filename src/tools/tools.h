#ifndef TOOLS_H
#define TOOLS_H

#include "utils/cJSON.h"
#include "tool_wrapper.h"

// Function pointer type for tools
// args: JSON array of arguments
// Returns: Allocated string containing the result (caller must free)
typedef char* (*tool_func_t)(cJSON* args);

// Tool registration structure
typedef struct {
    char* name;
    char* description;
    char* args_json; // JSON string describing arguments (e.g. "[\"arg1\"]")
    tool_func_t func;
} Tool;

// --- Registry Functions ---
void tools_init(void);
void tools_register_all(void); // Defined in tool_list.c
void tools_register(const char* name, const char* desc, const char* args_desc, tool_func_t func);
Tool* tools_find(const char* name);
char* tools_get_descriptions(void); // Returns JSON string of all tools

// --- Concrete Tools ---
// (No longer needed to expose specific tool functions here if using tool_list.c to aggregate)
// char* tool_run_shell(cJSON* args); 

#endif // TOOLS_H
