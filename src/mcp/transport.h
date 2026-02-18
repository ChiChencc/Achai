#ifndef MCP_TRANSPORT_H
#define MCP_TRANSPORT_H

#include <unistd.h>
#include <sys/types.h>

typedef struct {
    pid_t pid;
    int fd_in;  // Write to child's stdin
    int fd_out; // Read from child's stdout
    int fd_err; // Read from child's stderr
} McpTransport;

// Spawn a child process and return the transport
// command: The command to execute
// args: Null-terminated array of arguments
McpTransport* mcp_transport_spawn(const char* command, char* const args[]);

// Close the transport and kill/wait for the child process
void mcp_transport_close(McpTransport* transport);

// Send data to the child process
// Returns number of bytes written, or -1 on error
ssize_t mcp_transport_write(McpTransport* transport, const void* data, size_t len);

// Read data from the child process
// Returns number of bytes read, 0 on EOF, or -1 on error
ssize_t mcp_transport_read(McpTransport* transport, void* buffer, size_t len);

#endif // MCP_TRANSPORT_H
