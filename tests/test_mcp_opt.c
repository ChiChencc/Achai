#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "utils/logger.h"
#include "mcp/client.h"
#include "utils/cJSON.h"

// Mock tools_register_all to avoid linking tool_list.c and all tool implementations
void tools_register_all(void) {
    // Do nothing
}

int main() {
    // Initialize logger
    // logger_init(); 
    // Set level manually as requested
    extern int g_log_level;
    g_log_level = LOG_LEVEL_DEBUG;

    printf("Starting MCP optimization test...\n");

    // Create McpClient running the python script
    // We need absolute path for reliability or relative to CWD
    char *args[] = {"python3", "tests/mock_mcp_server.py", NULL};
    
    // run from current directory
    McpClient *client = mcp_client_create("python3", args, ".", NULL);
    if (!client) {
        fprintf(stderr, "Failed to create MCP client\n");
        return 1;
    }

    // Call "ping"
    printf("Sending ping request...\n");
    cJSON *result = mcp_client_call(client, "ping", NULL);

    // Verify result is "success"
    int passed = 0;
    if (result && cJSON_IsString(result) && strcmp(result->valuestring, "success") == 0) {
        printf("Test PASSED: Result is 'success'\n");
        passed = 1;
    } else {
        printf("Test FAILED: Result is not 'success'\n");
        if (result) {
            char *json_str = cJSON_Print(result);
            printf("Received: %s\n", json_str);
            cJSON_free(json_str);
        } else {
            printf("Received: NULL\n");
        }
    }

    if (result) {
        cJSON_Delete(result);
    }
    mcp_client_destroy(client);
    
    return passed ? 0 : 1;
}
