#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "tools.h"
#include "../utils/cJSON.h"

#define MAX_TOOLS 10

static Tool tool_registry[MAX_TOOLS];
static int tool_count = 0;

void tools_init(void) {
    tool_count = 0;
    // Register all tools via static list
    tools_register_all();
}

void tools_register(const char* name, const char* desc, const char* args_desc, tool_func_t func) {
    if (tool_count >= MAX_TOOLS) return;
    
    Tool* t = &tool_registry[tool_count++];
    t->name = strdup(name);
    t->description = strdup(desc);
    t->args_json = strdup(args_desc);
    t->func = func;
}

Tool* tools_find(const char* name) {
    for (int i = 0; i < tool_count; i++) {
        if (strcmp(tool_registry[i].name, name) == 0) {
            return &tool_registry[i];
        }
    }
    return NULL;
}

char* tools_get_descriptions(void) {
    cJSON* arr = cJSON_CreateArray();
    
    for (int i = 0; i < tool_count; i++) {
        cJSON* obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "tool_name", tool_registry[i].name);
        cJSON_AddStringToObject(obj, "tool_desc", tool_registry[i].description);
        
        // Parse args_json to add as array, or add as raw string if parse fails
        cJSON* args = cJSON_Parse(tool_registry[i].args_json);
        if (args) {
            cJSON_AddItemToObject(obj, "tool_args", args);
        } else {
            // Fallback
            cJSON* args_fallback = cJSON_CreateArray();
            cJSON_AddItemToArray(args_fallback, cJSON_CreateString(tool_registry[i].args_json));
            cJSON_AddItemToObject(obj, "tool_args", args_fallback);
        }
        
        cJSON_AddItemToArray(arr, obj);
    }
    
    char* json_str = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return json_str;
}
