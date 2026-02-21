#include "mcp/manager/manager.h"
#include "mcp/client/http_client.h"
#include "mcp/client/process_client.h"
#include "tools/tools.h"
#include "utils/cJSON.h"
#include "utils/logger.h"
#include "utils/sds.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_MCP_SERVERS 10

typedef enum {
    MCP_SERVER_TYPE_HTTP,
    MCP_SERVER_TYPE_STDIO
} McpServerType;

typedef struct {
    char *name;
    McpServerType type;
    void *client; // McpHttpClient* or McpProcessClient*
} McpServerContext;

static McpServerContext g_servers[MAX_MCP_SERVERS];
static int g_server_count = 0;

// Internal struct for tool proxy user_data
typedef struct {
    McpServerContext *server;
    char *tool_name;
} ToolProxyData;

// --- Helper Functions ---

// Helper to duplicate string using cJSON allocator (required for compatibility with agent's cJSON_free)
static char* mcp_strdup(const char* s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1;
    char* copy = (char*)cJSON_malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

// Extract text content from MCP result JSON
// Input: "result" object (cJSON)
// Output: allocated string (caller must free)
static char* extract_text_content(cJSON *result) {
    if (!result) return NULL;
    
    cJSON *content = cJSON_GetObjectItem(result, "content");
    if (cJSON_IsArray(content)) {
        cJSON *item = cJSON_GetArrayItem(content, 0); // Get first item
        if (item) {
            cJSON *text = cJSON_GetObjectItem(item, "text");
            if (cJSON_IsString(text) && text->valuestring) {
                return mcp_strdup(text->valuestring);
            }
        }
    }
    return NULL;
}

// --- Connection / Handshake ---

// Perform handshake (initialize + notifications/initialized) with the server
// Returns 0 on success, -1 on failure
static int mcp_server_handshake(McpServerContext *ctx) {
    if (!ctx) return -1;
    
    if (ctx->type == MCP_SERVER_TYPE_HTTP) {
        McpHttpClient *client = (McpHttpClient *)ctx->client;
        
        LOG_I("[MCP] Handshaking with %s...", ctx->name);

        // 1. Initialize
        // Note: Streamable HTTP transport sends messages directly via POST to the endpoint.
        const char *init_payload = "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{},\"clientInfo\":{\"name\":\"achai\",\"version\":\"1.0\"}}}";
        
        char *init_resp = mcp_http_client_send_message(client, init_payload);
        if (init_resp) {
            free(init_resp);
            // 2. Initialized Notification
            char *notif_resp = mcp_http_client_send_message(client, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}");
            if (notif_resp) free(notif_resp);
            LOG_I("[MCP] Handshake success: %s", ctx->name);
            return 0;
        } else {
            LOG_E("[MCP] Handshake failed: %s", ctx->name);
            return -1;
        }
    } else if (ctx->type == MCP_SERVER_TYPE_STDIO) {
        // Stdio initialization is handled once during startup.
        // We don't support re-handshaking stdio without restarting the process.
        return 0;
    }
    return -1;
}

// --- Tool Proxy ---

static char* mcp_tool_proxy(cJSON* args, void* user_data) {
    ToolProxyData *data = (ToolProxyData *)user_data;
    if (!data || !data->server) return mcp_strdup("Error: Internal tool configuration error");

    McpServerContext *ctx = data->server;
    char *final_output = NULL;

    LOG_I("[MCP] Calling tool '%s' on server '%s'...", data->tool_name, ctx->name);

    if (ctx->type == MCP_SERVER_TYPE_HTTP) {
        McpHttpClient *client = (McpHttpClient *)ctx->client;

        // Construct JSON-RPC Request
        cJSON *req = cJSON_CreateObject();
        cJSON_AddStringToObject(req, "jsonrpc", "2.0");
        cJSON_AddStringToObject(req, "method", "tools/call");
        cJSON_AddNumberToObject(req, "id", 1); // TODO: Unique ID
        
        cJSON *params = cJSON_CreateObject();
        cJSON_AddStringToObject(params, "name", data->tool_name);
        if (args) {
            // Check if args is an array and the first element is an object (standard achai behavior for tools)
            // But MCP expects an object for "arguments"
            if (cJSON_IsArray(args) && cJSON_GetArraySize(args) > 0) {
                 cJSON *first_arg = cJSON_GetArrayItem(args, 0);
                 if (cJSON_IsObject(first_arg)) {
                     // Unwrap: use the first object as arguments
                     cJSON_AddItemToObject(params, "arguments", cJSON_Duplicate(first_arg, 1));
                 } else {
                     // Not an object? Pass as is (maybe wrong, but safe fallback)
                     cJSON_AddItemToObject(params, "arguments", cJSON_Duplicate(args, 1));
                 }
            } else if (cJSON_IsObject(args)) {
                // Already an object
                cJSON_AddItemToObject(params, "arguments", cJSON_Duplicate(args, 1));
            } else {
                // Empty array or other type
                cJSON_AddObjectToObject(params, "arguments");
            }
        } else {
            cJSON_AddObjectToObject(params, "arguments");
        }
        cJSON_AddItemToObject(req, "params", params);
        
        char *json_str = cJSON_PrintUnformatted(req);
        cJSON_Delete(req);
        
        // Blocking HTTP POST (Streamable HTTP)
        char *response = mcp_http_client_send_message(client, json_str);
        
        // Retry logic for session expiration / network failure
        if (!response) {
            LOG_W("[MCP] Request to %s failed, attempting reconnection...", ctx->name);
            mcp_http_client_reset_session(client);
            if (mcp_server_handshake(ctx) == 0) {
                 LOG_I("[MCP] Reconnection successful, retrying tool call...");
                 response = mcp_http_client_send_message(client, json_str);
            } else {
                 LOG_E("[MCP] Reconnection failed.");
            }
        }
        
        cJSON_free(json_str);
        
        if (!response) {
            return mcp_strdup("Error: Failed to send request to MCP server");
        }
        
        cJSON *resp_json = cJSON_Parse(response);
        free(response);
        
        if (!resp_json) return mcp_strdup("Error: Invalid JSON response from MCP server");
        
        cJSON *result = cJSON_GetObjectItem(resp_json, "result");
        if (result) {
            final_output = extract_text_content(result);
        } else {
            cJSON *error = cJSON_GetObjectItem(resp_json, "error");
            if (error) {
                cJSON *msg = cJSON_GetObjectItem(error, "message");
                if (cJSON_IsString(msg)) {
                    sds err_msg = sdscatprintf(sdsempty(), "Error from MCP: %s", msg->valuestring);
                    final_output = mcp_strdup(err_msg);
                    sdsfree(err_msg);
                }
            }
        }
        cJSON_Delete(resp_json);

    } else if (ctx->type == MCP_SERVER_TYPE_STDIO) {
        McpProcessClient *client = (McpProcessClient *)ctx->client;
        
        cJSON *params = cJSON_CreateObject();
        cJSON_AddStringToObject(params, "name", data->tool_name);
        if (args) {
            // Unwrap args if needed (same as HTTP)
            if (cJSON_IsArray(args) && cJSON_GetArraySize(args) > 0) {
                 cJSON *first_arg = cJSON_GetArrayItem(args, 0);
                 if (cJSON_IsObject(first_arg)) {
                     cJSON_AddItemToObject(params, "arguments", cJSON_Duplicate(first_arg, 1));
                 } else {
                     cJSON_AddItemToObject(params, "arguments", cJSON_Duplicate(args, 1));
                 }
            } else if (cJSON_IsObject(args)) {
                cJSON_AddItemToObject(params, "arguments", cJSON_Duplicate(args, 1));
            } else {
                cJSON_AddObjectToObject(params, "arguments");
            }
        } else {
            cJSON_AddObjectToObject(params, "arguments");
        }

        // Blocking Call
        cJSON *result = mcp_process_client_call(client, "tools/call", params);
        cJSON_Delete(params);

        if (result) {
            final_output = extract_text_content(result);
            cJSON_Delete(result);
        } else {
            final_output = mcp_strdup("Error: Tool call failed or returned error");
        }
    }

    return final_output ? final_output : mcp_strdup("Error: No content in MCP response");
}

// --- Discovery ---

static void discover_tools(McpServerContext *ctx) {
    cJSON *tools_list = NULL;
    
    if (ctx->type == MCP_SERVER_TYPE_HTTP) {
        McpHttpClient *client = (McpHttpClient *)ctx->client;
        
        // 1. Initialize & Handshake
        if (mcp_server_handshake(ctx) != 0) {
            return;
        }

        // 2. List Tools
        const char *list_payload = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/list\"}";
        char *list_resp = mcp_http_client_send_message(client, list_payload);
        if (list_resp) {
            cJSON *json = cJSON_Parse(list_resp);
            if (json) {
                cJSON *res = cJSON_GetObjectItem(json, "result");
                if (res) {
                    tools_list = cJSON_Duplicate(cJSON_GetObjectItem(res, "tools"), 1);
                }
                cJSON_Delete(json);
            }
            free(list_resp);
        }

    } else if (ctx->type == MCP_SERVER_TYPE_STDIO) {
        McpProcessClient *client = (McpProcessClient *)ctx->client;

        // 1. Initialize
        cJSON *init_params = cJSON_CreateObject();
        cJSON_AddStringToObject(init_params, "protocolVersion", "2024-11-05");
        cJSON_AddItemToObject(init_params, "capabilities", cJSON_CreateObject());
        cJSON *clientInfo = cJSON_CreateObject();
        cJSON_AddStringToObject(clientInfo, "name", "achai");
        cJSON_AddStringToObject(clientInfo, "version", "1.0");
        cJSON_AddItemToObject(init_params, "clientInfo", clientInfo);

        cJSON *init_res = mcp_process_client_call(client, "initialize", init_params);
        cJSON_Delete(init_params);

        if (init_res) {
            cJSON_Delete(init_res);
            mcp_process_client_notify(client, "notifications/initialized", NULL);
        } else {
            LOG_E("[MCP] Failed to initialize %s (stdio)", ctx->name);
            return;
        }

        // 2. List Tools
        cJSON *list_res = mcp_process_client_call(client, "tools/list", NULL);
        if (list_res) {
            tools_list = cJSON_Duplicate(cJSON_GetObjectItem(list_res, "tools"), 1);
            cJSON_Delete(list_res);
        }
    }

    // 3. Register Tools
    if (tools_list) {
        cJSON *tool;
        int tool_count = 0;
        cJSON_ArrayForEach(tool, tools_list) {
            cJSON *name = cJSON_GetObjectItem(tool, "name");
            cJSON *desc = cJSON_GetObjectItem(tool, "description");
            cJSON *schema = cJSON_GetObjectItem(tool, "inputSchema");
            
            if (cJSON_IsString(name)) {
                // LOG_I("[MCP] Discovered tool: %s (%s)", name->valuestring, ctx->name);
                printf("[MCP] [%s] %s\n", ctx->name, name->valuestring);
                
                ToolProxyData *data = (ToolProxyData*)malloc(sizeof(ToolProxyData));
                data->server = ctx;
                data->tool_name = strdup(name->valuestring);
                
                char *schema_str = cJSON_PrintUnformatted(schema);
                
                tools_register(
                    data->tool_name,
                    desc ? desc->valuestring : "MCP Tool",
                    schema_str,
                    mcp_tool_proxy,
                    data
                );
                
                cJSON_free(schema_str);
                tool_count++;
            }
        }
        LOG_I("[MCP] Discovered %d tools from server: %s", tool_count, ctx->name);
        cJSON_Delete(tools_list);
    }
}

// --- Init & Cleanup ---

int mcp_manager_init(void) {
    const char *env_config_path = getenv("ACHAI_MCP_CONFIG");
    const char *config_filename = "mcp_config.json";
    char config_path[512];
    FILE *f = NULL;
    
    // 0. Try Environment Variable first
    if (env_config_path) {
        snprintf(config_path, sizeof(config_path), "%s", env_config_path);
        f = fopen(config_path, "r");
        if (f) {
            LOG_I("[MCP] Loading config from env ACHAI_MCP_CONFIG: %s", config_path);
        } else {
            LOG_W("[MCP] Warning: ACHAI_MCP_CONFIG set to '%s' but file not found.", config_path);
        }
    }
    
    // 1. Try current directory
    if (!f) {
        snprintf(config_path, sizeof(config_path), "%s", config_filename);
        f = fopen(config_path, "r");
    }
    
    // 2. Try parent directory (useful if running from build/)
    if (!f) {
        snprintf(config_path, sizeof(config_path), "../%s", config_filename);
        f = fopen(config_path, "r");
    }
    
    // 3. Try grandparent directory
    if (!f) {
        snprintf(config_path, sizeof(config_path), "../../%s", config_filename);
        f = fopen(config_path, "r");
    }

    if (!f) {
        LOG_I("[MCP] No mcp_config.json found in current or parent directories.");
        return 0;
    }
    
    if (!env_config_path || (env_config_path && strcmp(config_path, env_config_path) != 0)) {
         LOG_I("[MCP] Loading config from: %s", config_path);
    }
    
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f);
    fseek(f, 0, SEEK_SET);
    
    if (fsize < 0) {
        LOG_E("[MCP] Failed to determine file size: %s", config_path);
        fclose(f);
        return -1;
    }

    char *json_content = malloc(fsize + 1);
    if (!json_content) { fclose(f); return -1; }
    
    size_t read_size = fread(json_content, 1, fsize, f);
    if (read_size != (size_t)fsize) {
        LOG_W("[MCP] Warning: Read %zu bytes, expected %ld bytes", read_size, fsize);
    }
    
    json_content[read_size] = 0; // Null terminate using actual read size
    fclose(f);
    
    cJSON *config = cJSON_Parse(json_content);
    free(json_content);
    if (!config) return -1;
    
    cJSON *servers = cJSON_GetObjectItem(config, "mcpServers");
    if (!servers || !cJSON_IsObject(servers)) {
        cJSON_Delete(config);
        return 0;
    }

    cJSON *server_item = NULL;
    cJSON_ArrayForEach(server_item, servers) {
        if (g_server_count >= MAX_MCP_SERVERS) break;
        
        const char *server_name = server_item->string;
        cJSON *url = cJSON_GetObjectItem(server_item, "url");
        cJSON *command = cJSON_GetObjectItem(server_item, "command");

        if (cJSON_IsString(url)) {
            // Streamable HTTP
            cJSON *key = cJSON_GetObjectItem(server_item, "api_key");
            LOG_I("[MCP] Connecting to Streamable HTTP server: %s", server_name);
            
            McpHttpClient *client = mcp_http_client_create(url->valuestring, key ? key->valuestring : NULL);
            if (client) {
                g_servers[g_server_count].name = strdup(server_name);
                g_servers[g_server_count].type = MCP_SERVER_TYPE_HTTP;
                g_servers[g_server_count].client = client;
                discover_tools(&g_servers[g_server_count]);
                g_server_count++;
            }
        } else if (cJSON_IsString(command)) {
            // Stdio
            LOG_I("[MCP] Starting Stdio server: %s", server_name);
            
            // Parse args
            cJSON *args_json = cJSON_GetObjectItem(server_item, "args");
            int argc = 0;
            char **argv = NULL;
            
            if (cJSON_IsArray(args_json)) {
                argc = cJSON_GetArraySize(args_json);
                argv = malloc(sizeof(char*) * (argc + 2)); // +1 for command, +1 for NULL
                
                // argv[0] must be the command name
                argv[0] = strdup(command->valuestring); 
                
                int i = 1;
                cJSON *arg;
                cJSON_ArrayForEach(arg, args_json) {
                    if (cJSON_IsString(arg)) {
                        argv[i++] = strdup(arg->valuestring);
                    }
                }
                argv[i] = NULL;
            } else {
                 // Even if no args, argv[0] must be command
                 argv = malloc(sizeof(char*) * 2);
                 argv[0] = strdup(command->valuestring);
                 argv[1] = NULL;
            }
            
            // Parse env
            cJSON *env_json = cJSON_GetObjectItem(server_item, "env");
            char **envp = NULL; 
            if (cJSON_IsObject(env_json)) {
                int envc = cJSON_GetArraySize(env_json);
                envp = malloc(sizeof(char*) * (envc + 1));
                int i = 0;
                cJSON *val;
                cJSON_ArrayForEach(val, env_json) {
                    if (cJSON_IsString(val)) {
                        sds env_str = sdscatprintf(sdsempty(), "%s=%s", val->string, val->valuestring);
                        envp[i++] = strdup(env_str); // Needs to be freed later
                        sdsfree(env_str);
                    }
                }
                envp[i] = NULL;
            }
            
            McpProcessClient *client = mcp_process_client_create(command->valuestring, argv, NULL, envp);
            
            // Cleanup argv/envp strings
            if (argv) {
                for (int i = 0; argv[i]; i++) free(argv[i]);
                free(argv);
            }
            if (envp) {
                for (int i = 0; envp[i]; i++) free(envp[i]);
                free(envp);
            }
            
            if (client) {
                g_servers[g_server_count].name = strdup(server_name);
                g_servers[g_server_count].type = MCP_SERVER_TYPE_STDIO;
                g_servers[g_server_count].client = client;
                discover_tools(&g_servers[g_server_count]);
                g_server_count++;
            } else {
                LOG_E("[MCP] Failed to spawn stdio server: %s", server_name);
            }
        }
    }
    
    cJSON_Delete(config);
    return 0;
}

void mcp_manager_cleanup(void) {
    for (int i = 0; i < g_server_count; i++) {
        if (g_servers[i].client) {
            if (g_servers[i].type == MCP_SERVER_TYPE_HTTP) {
                mcp_http_client_destroy((McpHttpClient*)g_servers[i].client);
            } else if (g_servers[i].type == MCP_SERVER_TYPE_STDIO) {
                mcp_process_client_destroy((McpProcessClient*)g_servers[i].client);
            }
        }
        if (g_servers[i].name) free(g_servers[i].name);
    }
    g_server_count = 0;
}
