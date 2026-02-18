#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mcp/client.h"
#include "mcp/protocol.h"
#include "utils/logger.h"

McpClient* mcp_client_create(const char* command, char* const args[]) {
    McpTransport* transport = mcp_transport_spawn(command, args);
    if (!transport) return NULL;
    
    McpClient* client = malloc(sizeof(McpClient));
    client->transport = transport;
    client->next_id = 1;
    
    return client;
}

void mcp_client_destroy(McpClient* client) {
    if (!client) return;
    if (client->transport) {
        mcp_transport_close(client->transport);
    }
    free(client);
}

// Read until newline
static char* read_line(McpTransport* transport) {
    // This is inefficient but simple: read byte by byte
    size_t capacity = 1024;
    size_t len = 0;
    char* buf = malloc(capacity);
    if (!buf) return NULL;
    
    char c;
    while (mcp_transport_read(transport, &c, 1) > 0) {
        if (c == '\n') {
            break;
        }
        if (len + 1 >= capacity) {
            capacity *= 2;
            char* new_buf = realloc(buf, capacity);
            if (!new_buf) {
                free(buf);
                return NULL;
            }
            buf = new_buf;
        }
        buf[len++] = c;
    }
    
    if (len == 0) {
        // EOF or error before reading anything
        free(buf);
        return NULL;
    }
    
    buf[len] = '\0';
    return buf;
}

cJSON* mcp_client_call(McpClient* client, const char* method, cJSON* params) {
    if (!client || !client->transport) return NULL;
    
    int id = client->next_id++;
    char* req_str = mcp_create_request(method, params, id);
    if (!req_str) return NULL;
    
    // Send request (append newline)
    size_t req_len = strlen(req_str);
    char* full_req = malloc(req_len + 2);
    if (!full_req) {
        free(req_str);
        return NULL;
    }
    strcpy(full_req, req_str);
    strcat(full_req, "\n");
    free(req_str);
    
    if (mcp_transport_write(client->transport, full_req, strlen(full_req)) == -1) {
        LOG_E("Failed to send request: %s", method);
        free(full_req);
        return NULL;
    }
    free(full_req);
    
    // Wait for response with matching ID
    while (1) {
        char* line = read_line(client->transport);
        if (!line) {
            LOG_E("Connection closed while waiting for response");
            return NULL;
        }
        
        // LOG_D("Received: %s", line);
        
        McpResponse* resp = mcp_parse_response(line);
        free(line);
        
        if (!resp) continue; // Invalid JSON or not a response
        
        if (resp->id == id) {
            // Found our response
            cJSON* result = NULL;
            if (resp->error) {
                char* err_str = cJSON_Print(resp->error);
                LOG_E("MCP Error: %s", err_str);
                free(err_str);
            } else if (resp->result) {
                result = cJSON_Duplicate(resp->result, 1);
            }
            mcp_free_response(resp);
            return result;
        }
        
        mcp_free_response(resp);
    }
}

void mcp_client_notify(McpClient* client, const char* method, cJSON* params) {
    if (!client || !client->transport) return;
    
    cJSON* req = cJSON_CreateObject();
    cJSON_AddStringToObject(req, "jsonrpc", "2.0");
    cJSON_AddStringToObject(req, "method", method);
    if (params) {
        cJSON_AddItemToObject(req, "params", cJSON_Duplicate(params, 1));
    }
    
    char* str = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    
    if (str) {
        size_t len = strlen(str);
        char* full = malloc(len + 2);
        strcpy(full, str);
        strcat(full, "\n");
        mcp_transport_write(client->transport, full, len + 1);
        free(full);
        free(str);
    }
}
