#ifndef MCP_MANAGER_H
#define MCP_MANAGER_H

// Initialize MCP manager: read config, start servers, discover tools
void mcp_manager_init(const char* config_path);

// Cleanup
void mcp_manager_cleanup(void);

#endif // MCP_MANAGER_H
