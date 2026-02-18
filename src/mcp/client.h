#ifndef MCP_CLIENT_H
#define MCP_CLIENT_H

#include "mcp/transport.h"
#include "utils/cJSON.h"

typedef struct {
    McpTransport* transport;
    int next_id;
} McpClient;

// Create a new MCP client
McpClient* mcp_client_create(const char* command, char* const args[]);

// Destroy the client
void mcp_client_destroy(McpClient* client);

// Send a request and wait for the response
// Returns the result JSON object (caller must free), or NULL on error
cJSON* mcp_client_call(McpClient* client, const char* method, cJSON* params);

// Send a notification (no response expected)
void mcp_client_notify(McpClient* client, const char* method, cJSON* params);

#endif // MCP_CLIENT_H
