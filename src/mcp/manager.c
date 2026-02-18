#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mcp/manager.h"
#include "mcp/client.h"
#include "tools/tools.h"
#include "utils/cJSON.h"
#include "utils/logger.h"

typedef struct {
    char* name;
    McpClient* client;
} McpServerContext;

static McpServerContext* servers = NULL;
static int server_count = 0;

typedef struct {
    McpClient* client;
    char* tool_name;
} McpToolContext;

// Proxy function that forwards tool calls to the MCP server
static char* mcp_tool_proxy(cJSON* args, void* user_data) {
    McpToolContext* ctx = (McpToolContext*)user_data;
    if (!ctx || !ctx->client) {
        return strdup("Error: MCP client not available");
    }
    
    // Construct params for tools/call
    cJSON* call_params = cJSON_CreateObject();
    cJSON_AddStringToObject(call_params, "name", ctx->tool_name);
    // args passed to this function is the arguments object/array
    // MCP expects "arguments" to be a dictionary of arguments
    // If args is array (from our tool system legacy), we might need to convert?
    // But wait, our tool system passes cJSON* args.
    // If the tool was registered with a JSON schema, the LLM should generate an object matching that schema.
    // If the tool was registered with a simple list, it might generate an array?
    // No, `agent.c` parsing usually produces an object if the tool definition is an object?
    // Let's check `agent.c`.
    
    // Assuming args is the arguments object/dictionary.
    if (args) {
        cJSON_AddItemToObject(call_params, "arguments", cJSON_Duplicate(args, 1));
    } else {
        cJSON_AddItemToObject(call_params, "arguments", cJSON_CreateObject());
    }
    
    // Call the tool
    cJSON* result = mcp_client_call(ctx->client, "tools/call", call_params);
    cJSON_Delete(call_params);
    
    if (!result) {
        return strdup("Error: Tool execution failed (no response or error)");
    }
    
    // Parse result
    cJSON* content = cJSON_GetObjectItem(result, "content");
    char* str = NULL;
    
    if (content && cJSON_IsArray(content)) {
        // Extract text from content items
        // [{type: "text", text: "..."}]
        cJSON* item;
        size_t total_len = 0;
        
        // First pass: calculate length
        cJSON_ArrayForEach(item, content) {
            cJSON* type = cJSON_GetObjectItem(item, "type");
            cJSON* text = cJSON_GetObjectItem(item, "text");
            if (type && cJSON_IsString(type) && strcmp(type->valuestring, "text") == 0 &&
                text && cJSON_IsString(text)) {
                total_len += strlen(text->valuestring) + 1; // +1 for newline or space
            }
        }
        
        if (total_len > 0) {
            str = malloc(total_len + 1);
            str[0] = '\0';
            
            cJSON_ArrayForEach(item, content) {
                cJSON* type = cJSON_GetObjectItem(item, "type");
                cJSON* text = cJSON_GetObjectItem(item, "text");
                if (type && cJSON_IsString(type) && strcmp(type->valuestring, "text") == 0 &&
                    text && cJSON_IsString(text)) {
                    strcat(str, text->valuestring);
                    // strcat(str, "\n"); // Optional separator
                }
            }
        } else {
             // Fallback to JSON dump if no text content found
             str = cJSON_Print(content);
        }
    } else {
        str = cJSON_Print(result);
    }
    
    cJSON_Delete(result);
    return str ? str : strdup("(Empty result)");
}

static void register_server_tools(McpClient* client, const char* server_name) {
    // Call tools/list
    cJSON* result = mcp_client_call(client, "tools/list", NULL);
    if (!result) {
        LOG_E("Failed to list tools for server %s", server_name);
        return;
    }
    
    cJSON* tools = cJSON_GetObjectItem(result, "tools");
    if (!tools || !cJSON_IsArray(tools)) {
        LOG_E("Invalid tools list format for server %s", server_name);
        cJSON_Delete(result);
        return;
    }
    
    cJSON* tool;
    cJSON_ArrayForEach(tool, tools) {
        cJSON* name = cJSON_GetObjectItem(tool, "name");
        cJSON* desc = cJSON_GetObjectItem(tool, "description");
        cJSON* schema = cJSON_GetObjectItem(tool, "inputSchema");
        
        if (!name || !cJSON_IsString(name)) continue;
        
        // Create context
        McpToolContext* ctx = malloc(sizeof(McpToolContext));
        ctx->client = client;
        ctx->tool_name = strdup(name->valuestring);
        
        // Convert schema to string for registration
        char* args_json = NULL;
        if (schema) {
            args_json = cJSON_PrintUnformatted(schema);
        } else {
            args_json = strdup("{}");
        }
        
        // Register tool
        tools_register(
            name->valuestring,
            desc ? desc->valuestring : "",
            args_json,
            mcp_tool_proxy,
            ctx
        );
        
        free(args_json);
        LOG_I("Registered MCP tool: %s (from %s)", name->valuestring, server_name);
    }
    
    cJSON_Delete(result);
}

void mcp_manager_init(const char* config_path) {
    // Read config file
    FILE* f = fopen(config_path, "r");
    if (!f) {
        LOG_W("MCP config file not found: %s", config_path);
        return;
    }
    
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    char* data = malloc(len + 1);
    if (fread(data, 1, len, f) != (size_t)len) {
        LOG_E("Failed to read MCP config");
        free(data);
        fclose(f);
        return;
    }
    data[len] = '\0';
    fclose(f);
    
    cJSON* config = cJSON_Parse(data);
    free(data);
    
    if (!config) {
        LOG_E("Failed to parse MCP config JSON");
        return;
    }
    
    cJSON* mcpServers = cJSON_GetObjectItem(config, "mcpServers");
    if (!mcpServers || !cJSON_IsObject(mcpServers)) {
        LOG_E("Invalid MCP config: missing mcpServers object");
        cJSON_Delete(config);
        return;
    }
    
    // Iterate over servers
    cJSON* server = mcpServers->child;
    while (server) {
        cJSON* cmd_obj = cJSON_GetObjectItem(server, "command");
        cJSON* args_obj = cJSON_GetObjectItem(server, "args");
        // env is ignored for now
        
        if (cmd_obj && cJSON_IsString(cmd_obj)) {
            const char* cmd = cmd_obj->valuestring;
            
            // Prepare args array
            int argc = 0;
            if (args_obj && cJSON_IsArray(args_obj)) {
                argc = cJSON_GetArraySize(args_obj);
            }
            
            char** argv = malloc((argc + 2) * sizeof(char*));
            argv[0] = strdup(cmd);
            
            for (int i = 0; i < argc; i++) {
                cJSON* arg = cJSON_GetArrayItem(args_obj, i);
                if (cJSON_IsString(arg)) {
                    argv[i + 1] = strdup(arg->valuestring);
                } else {
                    argv[i + 1] = strdup("");
                }
            }
            argv[argc + 1] = NULL;
            
            // Create client
            McpClient* client = mcp_client_create(cmd, argv);
            
            // Cleanup argv
            for (int i = 0; i < argc + 1; i++) {
                free(argv[i]);
            }
            free(argv);
            
            if (client) {
                // Initialize server (send initialize request)
                cJSON* init_params = cJSON_CreateObject();
                cJSON_AddStringToObject(init_params, "protocolVersion", "2024-11-05");
                cJSON* caps = cJSON_CreateObject();
                cJSON_AddItemToObject(init_params, "capabilities", caps);
                cJSON* client_info = cJSON_CreateObject();
                cJSON_AddStringToObject(client_info, "name", "Achai");
                cJSON_AddStringToObject(client_info, "version", "1.0");
                cJSON_AddItemToObject(init_params, "clientInfo", client_info);
                
                cJSON* init_res = mcp_client_call(client, "initialize", init_params);
                cJSON_Delete(init_params);
                
                if (init_res) {
                    cJSON_Delete(init_res);
                    mcp_client_notify(client, "notifications/initialized", NULL);
                    
                    // Add to server list
                    servers = realloc(servers, (server_count + 1) * sizeof(McpServerContext));
                    servers[server_count].name = strdup(server->string);
                    servers[server_count].client = client;
                    server_count++;
                    
                    LOG_I("MCP Server started: %s", server->string);
                    
                    // Register tools
                    register_server_tools(client, server->string);
                } else {
                    LOG_E("Failed to initialize MCP server: %s", server->string);
                    mcp_client_destroy(client);
                }
            } else {
                LOG_E("Failed to start MCP server: %s", server->string);
            }
        }
        
        server = server->next;
    }
    
    cJSON_Delete(config);
}

void mcp_manager_cleanup(void) {
    for (int i = 0; i < server_count; i++) {
        if (servers[i].name) free(servers[i].name);
        if (servers[i].client) mcp_client_destroy(servers[i].client);
    }
    if (servers) free(servers);
    servers = NULL;
    server_count = 0;
}
