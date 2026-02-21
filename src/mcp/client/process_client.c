#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "mcp/client/process_client.h"
#include "mcp/common/protocol.h"
#include "utils/cJSON.h"
#include "utils/logger.h"

McpProcessClient* mcp_process_client_create(const char* command, char* const args[], const char* cwd, char* const env[]) {
    McpTransport* transport = mcp_transport_spawn(command, args, cwd, env);
    if (!transport) return NULL;
    
    McpProcessClient* client = malloc(sizeof(McpProcessClient));
    client->transport = transport;
    client->next_id = 1;
    
    return client;
}

void mcp_process_client_destroy(McpProcessClient* client) {
    if (!client) return;
    if (client->transport) {
        mcp_transport_close(client->transport);
    }
    free(client);
}

cJSON* mcp_process_client_call(McpProcessClient* client, const char* method, cJSON* params) {
    if (!client || !client->transport) return NULL;
    
    int id = client->next_id++;
    char* req_str = mcp_create_request(method, params, id);
    if (!req_str) return NULL;
    
    // Send request (append newline)
    size_t req_len = strlen(req_str);
    char* full_req = malloc(req_len + 2);
    if (!full_req) {
        cJSON_free(req_str); // Use cJSON_free because req_str was allocated via cJSON_Print
        return NULL;
    }
    strcpy(full_req, req_str);
    strcat(full_req, "\n");
    cJSON_free(req_str); // Use cJSON_free
    
    if (mcp_transport_write(client->transport, full_req, strlen(full_req)) == -1) {
        LOG_E("Failed to send request: %s", method);
        free(full_req);
        return NULL;
    }
    free(full_req);
    
    // Wait for response with matching ID
    char buf[16384]; // 16KB buffer for response line
    int timeout_ms = 30000; // 30s timeout

    while (1) {
        ssize_t n = mcp_transport_read_line(client->transport, buf, sizeof(buf), timeout_ms);
        if (n <= 0) {
            LOG_E("Timeout or error waiting for response to %s (id=%d)", method, id);
            return NULL;
        }
        
        cJSON* json = cJSON_Parse(buf);
        if (!json) {
            LOG_W("Received invalid JSON line, ignoring");
            continue;
        }
        
        // Check for Notification (has "method" but no "id")
        if (cJSON_HasObjectItem(json, "method") && !cJSON_HasObjectItem(json, "id")) {
            cJSON* method_item = cJSON_GetObjectItem(json, "method");
            if (cJSON_IsString(method_item)) {
                LOG_I("MCP Notification: %s", method_item->valuestring);
            }
            cJSON_Delete(json);
            continue;
        }
        
        // Check for Response (has "id")
        cJSON* id_item = cJSON_GetObjectItem(json, "id");
        if (id_item) {
            int resp_id = 0;
            if (cJSON_IsNumber(id_item)) resp_id = id_item->valueint;
            else if (cJSON_IsString(id_item)) resp_id = atoi(id_item->valuestring);
            
            if (resp_id == id) {
                // Found our response
                cJSON* error = cJSON_DetachItemFromObject(json, "error");
                if (error) {
                    char* err_str = cJSON_Print(error);
                    LOG_E("MCP Error: %s", err_str);
                    cJSON_free(err_str);
                    cJSON_Delete(error);
                    cJSON_Delete(json);
                    return NULL;
                }
                
                cJSON* result = cJSON_DetachItemFromObject(json, "result");
                cJSON_Delete(json);
                return result;
            } else {
                LOG_W("Unexpected response ID: %d (expected %d)", resp_id, id);
                cJSON_Delete(json);
                continue;
            }
        }
        
        // Neither notification nor response with ID?
        cJSON_Delete(json);
    }
}

void mcp_process_client_notify(McpProcessClient* client, const char* method, cJSON* params) {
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
        cJSON_free(str); // Use cJSON_free
    }
}
