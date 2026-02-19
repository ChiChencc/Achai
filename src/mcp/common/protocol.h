#ifndef MCP_PROTOCOL_H
#define MCP_PROTOCOL_H

#include "utils/cJSON.h"

// JSON-RPC 2.0 structures
typedef struct {
    char* jsonrpc; // "2.0"
    char* method;
    cJSON* params;
    int id;
} McpRequest;

typedef struct {
    char* jsonrpc; // "2.0"
    cJSON* result;
    cJSON* error;
    int id;
} McpResponse;

// Create a JSON-RPC request string (caller must free)
char* mcp_create_request(const char* method, cJSON* params, int id);

// Parse a JSON-RPC response string
McpResponse* mcp_parse_response(const char* json_str);

// Free the response object
void mcp_free_response(McpResponse* response);

#endif // MCP_PROTOCOL_H
