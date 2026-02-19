#ifndef MCP_MANAGER_H
#define MCP_MANAGER_H

// Initialize MCP manager: read config, start servers, discover tools
int mcp_manager_init(void);

// Cleanup
void mcp_manager_cleanup(void);

#endif // MCP_MANAGER_H
