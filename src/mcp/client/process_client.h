#ifndef MCP_PROCESS_CLIENT_H
#define MCP_PROCESS_CLIENT_H

#include "mcp/transport/process_transport.h"
#include "utils/cJSON.h"

typedef struct {
    McpTransport* transport;
    int next_id;
} McpProcessClient;

// Create a new MCP client
McpProcessClient* mcp_process_client_create(const char* command, char* const args[], const char* cwd, char* const env[]);

// Destroy the client
void mcp_process_client_destroy(McpProcessClient* client);

// Send a request and wait for the response
// Returns the result JSON object (caller must free), or NULL on error
cJSON* mcp_process_client_call(McpProcessClient* client, const char* method, cJSON* params);

// Send a notification (no response expected)
void mcp_process_client_notify(McpProcessClient* client, const char* method, cJSON* params);

#endif // MCP_PROCESS_CLIENT_H
