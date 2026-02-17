#include "../tools.h"
#include "../../core/memory.h"
#include "../../utils/cJSON.h"
#include <string.h>
#include <stdlib.h>

// Tool: load_history
// Input: ["query string"]
// Output: JSON string of history

char* tool_load_history(cJSON* args) {
    if (!args) return strdup("Error: Missing arguments");
    
    char* query = NULL;
    
    if (cJSON_IsArray(args)) {
        cJSON* item = cJSON_GetArrayItem(args, 0);
        if (cJSON_IsString(item)) query = item->valuestring;
    } else if (cJSON_IsObject(args)) {
        cJSON* item = cJSON_GetObjectItem(args, "query");
        if (cJSON_IsString(item)) query = item->valuestring;
    }
    
    if (!query) return strdup("Error: Missing 'query' argument");
    
    char* result = memory_search_history(query, 5); // Limit 5
    
    if (!result) return strdup("No relevant history found.");
    return result;
}
