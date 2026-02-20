#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include "mcp/client/http_client.h"
#include "core/ipc.h"
#include "utils/logger.h"

int main() {
    logger_init();
    logger_set_level(LOG_LEVEL_DEBUG);
    
    // Just a compilation check and basic init check
    if (ipc_init() != 0) {
        LOG_E("Failed to init IPC");
        return 1;
    }
    
    const char *url = "http://localhost:8000/mcp";
    LOG_I("Creating MCP Client for %s", url);
    McpHttpClient *client = mcp_http_client_create(url, NULL);
    if (!client) {
        LOG_E("Failed to create client");
        return 1;
    }
    
    // No start function for HTTP client (it's stateless/request-based)
    // We can test sending a message if we had a mock server, but this is just a smoke test
    
    mcp_http_client_destroy(client);
    ipc_cleanup();
    LOG_I("MCP Client test passed (init/destroy)");
    return 0;
}
