#ifndef MCP_PROCESS_TRANSPORT_H
#define MCP_PROCESS_TRANSPORT_H

#include <unistd.h>
#include <sys/types.h>
#include <pthread.h>

typedef struct {
    pid_t pid;
    int fd_in;  // Write to child's stdin
    int fd_out; // Read from child's stdout
    int fd_err; // Read from child's stderr
    pthread_t stderr_thread; // Background thread for stderr reading
    
    // Buffer for read_line
    char read_buffer[4096];
    size_t read_buffer_pos;
    size_t read_buffer_len;
} McpTransport;

// Spawn a child process and return the transport
// command: The command to execute
// args: Null-terminated array of arguments
// cwd: The working directory for the child process (optional, NULL for current)
// env: Null-terminated array of environment variables (optional, NULL for current)
McpTransport* mcp_transport_spawn(const char* command, char* const args[], const char* cwd, char* const env[]);

// Close the transport and kill/wait for the child process
void mcp_transport_close(McpTransport* transport);

// Send data to the child process
// Returns number of bytes written, or -1 on error
ssize_t mcp_transport_write(McpTransport* transport, const void* data, size_t len);

// Read data from the child process
// Returns number of bytes read, 0 on EOF, or -1 on error
ssize_t mcp_transport_read(McpTransport* transport, void* buffer, size_t len);

// Read a line from the child process with timeout
// Returns number of bytes read (including newline), 0 on EOF/Timeout, or -1 on error
// buffer: Buffer to store the line
// size: Size of the buffer
// timeout_ms: Timeout in milliseconds
ssize_t mcp_transport_read_line(McpTransport* transport, char* buffer, size_t size, int timeout_ms);

#endif // MCP_PROCESS_TRANSPORT_H
