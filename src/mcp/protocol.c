#include <stdlib.h>
#include <string.h>
#include "mcp/protocol.h"
#include "utils/cJSON.h"

char* mcp_create_request(const char* method, cJSON* params, int id) {
    cJSON* req = cJSON_CreateObject();
    cJSON_AddStringToObject(req, "jsonrpc", "2.0");
    cJSON_AddStringToObject(req, "method", method);
    if (params) {
        // We take ownership of params if it's not duplicated?
        // No, caller usually passes a newly created object.
        // But to be safe and consistent with typical C APIs, we can duplicate.
        // However, usually we want to consume the params.
        // Let's assume ownership transfer if not const.
        // But here params is just a pointer.
        // Let's duplicate to be safe.
        cJSON_AddItemToObject(req, "params", cJSON_Duplicate(params, 1));
    }
    cJSON_AddNumberToObject(req, "id", id);
    
    char* str = cJSON_PrintUnformatted(req);
    cJSON_Delete(req);
    return str;
}

McpResponse* mcp_parse_response(const char* json_str) {
    cJSON* json = cJSON_Parse(json_str);
    if (!json) return NULL;
    
    McpResponse* resp = malloc(sizeof(McpResponse));
    if (!resp) {
        cJSON_Delete(json);
        return NULL;
    }
    memset(resp, 0, sizeof(McpResponse));
    
    cJSON* jsonrpc = cJSON_GetObjectItem(json, "jsonrpc");
    if (jsonrpc && cJSON_IsString(jsonrpc)) {
        resp->jsonrpc = strdup(jsonrpc->valuestring);
    }
    
    cJSON* result = cJSON_GetObjectItem(json, "result");
    if (result) {
        resp->result = cJSON_Duplicate(result, 1);
    }
    
    cJSON* error = cJSON_GetObjectItem(json, "error");
    if (error) {
        resp->error = cJSON_Duplicate(error, 1);
    }
    
    cJSON* id = cJSON_GetObjectItem(json, "id");
    if (id && cJSON_IsNumber(id)) {
        resp->id = id->valueint;
    }
    
    cJSON_Delete(json);
    return resp;
}

void mcp_free_response(McpResponse* response) {
    if (!response) return;
    if (response->jsonrpc) free(response->jsonrpc);
    if (response->result) cJSON_Delete(response->result);
    if (response->error) cJSON_Delete(response->error);
    free(response);
}
