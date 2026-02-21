#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "tools.h"
#include "utils/cJSON.h"

static Tool* tool_registry = NULL;
static int tool_count = 0;
static int tool_capacity = 0;

void tools_init(void) {
    // If already initialized, clear it first
    if (tool_registry) {
        tools_cleanup();
    }
    tool_count = 0;
    tool_capacity = 0;
    tool_registry = NULL;
    
    // Register all tools
    tools_register_all();
}

void tools_cleanup(void) {
    if (tool_registry) {
        for (int i = 0; i < tool_count; i++) {
            if (tool_registry[i].name) free(tool_registry[i].name);
            if (tool_registry[i].description) free(tool_registry[i].description);
            if (tool_registry[i].args_json) free(tool_registry[i].args_json);
        }
        free(tool_registry);
        tool_registry = NULL;
    }
    tool_count = 0;
    tool_capacity = 0;
}

void tools_register(const char* name, const char* desc, const char* args_desc, tool_func_t func, void* user_data) {
    if (tool_count >= tool_capacity) {
        int new_capacity = (tool_capacity == 0) ? 10 : tool_capacity * 2;
        Tool* new_registry = realloc(tool_registry, new_capacity * sizeof(Tool));
        if (!new_registry) {
            fprintf(stderr, "Error: Failed to expand tool registry.\n");
            return;
        }
        tool_registry = new_registry;
        tool_capacity = new_capacity;
    }
    
    Tool* t = &tool_registry[tool_count++];
    t->name = strdup(name);
    t->description = strdup(desc);
    t->args_json = strdup(args_desc);
    t->func = func;
    t->user_data = user_data;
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
    return json_str; // Caller must use cJSON_free
}
