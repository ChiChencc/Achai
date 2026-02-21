#ifndef TOOL_WRAPPER_H
#define TOOL_WRAPPER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "utils/cJSON.h"
#include "utils/logger.h"

// Helper to duplicate string using cJSON allocator
static inline char* cJSON_strdup(const char* str) {
    if (!str) return NULL;
    size_t len = strlen(str) + 1;
    char* copy = (char*)cJSON_malloc(len);
    if (copy) memcpy(copy, str, len);
    return copy;
}

// --- Tool Definition Macros ---

// Define a tool function
// Usage: DEFINE_TOOL(my_tool_name) { ... }
#define DEFINE_TOOL(name) \
    char* tool_##name(cJSON* args, void* user_data)

// --- Argument Parsing Macros ---

// Get a string argument at index idx
// Usage: GET_ARG_STR(0, my_var_name);
#define GET_ARG_STR(idx, name) \
    const char* name = NULL; \
    { \
        cJSON* _item = cJSON_GetArrayItem(args, idx); \
        if (_item && cJSON_IsString(_item)) { \
            name = _item->valuestring; \
        } else { \
            return cJSON_strdup("Error: Argument " #name " (index " #idx ") must be a string"); \
        } \
    }

// Get an integer argument at index idx
// Usage: GET_ARG_INT(0, my_var_name);
#define GET_ARG_INT(idx, name) \
    int name = 0; \
    { \
        cJSON* _item = cJSON_GetArrayItem(args, idx); \
        if (_item && cJSON_IsNumber(_item)) { \
            name = _item->valueint; \
        } else { \
            return cJSON_strdup("Error: Argument " #name " (index " #idx ") must be an integer"); \
        } \
    }

// Get a JSON object argument at index idx
// Usage: GET_ARG_OBJ(0, my_json_obj);
#define GET_ARG_OBJ(idx, name) \
    cJSON* name = NULL; \
    { \
        cJSON* _item = cJSON_GetArrayItem(args, idx); \
        if (_item && cJSON_IsObject(_item)) { \
            name = _item; \
        } else { \
            return cJSON_strdup("Error: Argument " #name " (index " #idx ") must be a JSON object"); \
        } \
    }

// --- Return Value Macros ---

// Return a string result
// Usage: RETURN_STRING("Hello World");
#define RETURN_STRING(str) return cJSON_strdup(str)

// Return an integer result (converted to string)
// Usage: RETURN_INT(123);
#define RETURN_INT(val) \
    { \
        char _buf[32]; \
        snprintf(_buf, sizeof(_buf), "%d", val); \
        return cJSON_strdup(_buf); \
    }

// Return a JSON object (as string)
// Usage: RETURN_JSON(my_cjson_obj);
// Note: This will print the JSON to string and you are responsible for freeing the cJSON object if needed,
// but usually cJSON object lifecycle is managed by caller or local scope. 
// cJSON_Print returns a new string that must be freed (which fits our tool signature).
#define RETURN_JSON(json_obj) \
    return cJSON_Print(json_obj)

// Return an error message
// Usage: RETURN_ERROR("Something went wrong");
#define RETURN_ERROR(msg) \
    { \
        char _buf[256]; \
        snprintf(_buf, sizeof(_buf), "Error: %s", msg); \
        return cJSON_strdup(_buf); \
    }

#endif // TOOL_WRAPPER_H