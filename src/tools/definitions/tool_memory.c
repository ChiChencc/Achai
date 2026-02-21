#include "tools.h"
#include "core/memory.h"
#include "utils/cJSON.h"
#include <string.h>
#include <stdlib.h>
#include "tools/tool_wrapper.h"

// Tool: load_history
// Input: ["query string"]
// Output: JSON string of history

char* tool_load_history(cJSON* args, void* user_data) {
    if (!args) return cJSON_strdup("Error: Missing arguments");
    
    char* query = NULL;
    
    if (cJSON_IsArray(args)) {
        cJSON* item = cJSON_GetArrayItem(args, 0);
        if (cJSON_IsString(item)) query = item->valuestring;
    } else if (cJSON_IsObject(args)) {
        cJSON* item = cJSON_GetObjectItem(args, "query");
        if (cJSON_IsString(item)) query = item->valuestring;
    }
    
    if (!query) return cJSON_strdup("Error: Missing 'query' argument");
    
    char* result = memory_search_history(query, 5); // Limit 5
    
    if (!result) return cJSON_strdup("No relevant history found.");
    return result;
}

// Tool: query_kv_memory
// Input: ["search pattern"] or {"pattern": "..."}
// Output: JSON object of matching KV pairs

char* tool_query_kv_memory(cJSON* args, void* user_data) {
    (void)user_data;
    if (!args) return cJSON_strdup("Error: Missing arguments");
    
    char* pattern = NULL;
    
    if (cJSON_IsArray(args)) {
        cJSON* item = cJSON_GetArrayItem(args, 0);
        if (cJSON_IsString(item)) pattern = item->valuestring;
    } else if (cJSON_IsObject(args)) {
        cJSON* item = cJSON_GetObjectItem(args, "pattern");
        if (cJSON_IsString(item)) pattern = item->valuestring;
    }
    
    if (!pattern) return cJSON_strdup("Error: Missing 'pattern' argument");
    
    char* result = memory_search_kv(pattern);
    
    if (!result || strcmp(result, "{}") == 0) {
        if (result) cJSON_free(result);
        return cJSON_strdup("No matching KV memory found.");
    }
    return result;
}
