#ifndef MCP_HTTP_CLIENT_H
#define MCP_HTTP_CLIENT_H

#include "utils/sds.h"
#include "mcp/common/protocol.h"

typedef struct {
    char *base_url;
    char *api_key;
    
    char *session_id; // Stored session ID from server
    
    // Internal buffer for response processing
    sds response_buffer;
} McpHttpClient;

// Create a new HTTP client
McpHttpClient *mcp_http_client_create(const char *url, const char *api_key);

// Destroy the client and free resources
void mcp_http_client_destroy(McpHttpClient *client);

// Send a JSON-RPC message via HTTP POST and return the response
// Returns a newly allocated string containing the response body (caller must free)
// Supports both application/json and text/event-stream responses
char *mcp_http_client_send_message(McpHttpClient *client, const char *json_payload);

// Reset the session ID
void mcp_http_client_reset_session(McpHttpClient *client);

#endif // MCP_HTTP_CLIENT_H
