#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#include "mcp/transport.h"
#include "utils/logger.h"

McpTransport* mcp_transport_spawn(const char* command, char* const args[]) {
    // We need 3 pipes:
    // 1. Parent write -> Child stdin (pipe_in)
    // 2. Child stdout -> Parent read (pipe_out)
    // 3. Child stderr -> Parent read (pipe_err)
    
    int pipe_in[2];  // Parent writes to pipe_in[1], child reads from pipe_in[0]
    int pipe_out[2]; // Child writes to pipe_out[1], parent reads from pipe_out[0]
    int pipe_err[2]; // Child writes to pipe_err[1], parent reads from pipe_err[0]
    
    if (pipe(pipe_in) == -1 || pipe(pipe_out) == -1 || pipe(pipe_err) == -1) {
        LOG_E("Failed to create pipes: %s", strerror(errno));
        return NULL;
    }
    
    pid_t pid = fork();
    if (pid == -1) {
        LOG_E("Failed to fork: %s", strerror(errno));
        return NULL;
    }
    
    if (pid == 0) {
        // Child process
        // Redirect stdin
        dup2(pipe_in[0], STDIN_FILENO);
        close(pipe_in[0]);
        close(pipe_in[1]);
        
        // Redirect stdout
        dup2(pipe_out[1], STDOUT_FILENO);
        close(pipe_out[0]);
        close(pipe_out[1]);
        
        // Redirect stderr
        dup2(pipe_err[1], STDERR_FILENO);
        close(pipe_err[0]);
        close(pipe_err[1]);
        
        // Execute command
        execvp(command, args);
        
        // If execvp returns, it failed
        fprintf(stderr, "Failed to execute command '%s': %s\n", command, strerror(errno));
        exit(1);
    } else {
        // Parent process
        close(pipe_in[0]);
        close(pipe_out[1]);
        close(pipe_err[1]);
        
        McpTransport* transport = malloc(sizeof(McpTransport));
        transport->pid = pid;
        transport->fd_in = pipe_in[1];
        transport->fd_out = pipe_out[0];
        transport->fd_err = pipe_err[0];
        
        LOG_I("Spawned MCP server process %d: %s", pid, command);
        return transport;
    }
}

void mcp_transport_close(McpTransport* transport) {
    if (!transport) return;
    
    close(transport->fd_in);
    close(transport->fd_out);
    close(transport->fd_err);
    
    // Kill the process if it's still running
    kill(transport->pid, SIGTERM);
    
    // Wait for it to exit
    int status;
    waitpid(transport->pid, &status, 0);
    
    LOG_I("MCP server process %d terminated", transport->pid);
    
    free(transport);
}

ssize_t mcp_transport_write(McpTransport* transport, const void* data, size_t len) {
    if (!transport) return -1;
    return write(transport->fd_in, data, len);
}

ssize_t mcp_transport_read(McpTransport* transport, void* buffer, size_t len) {
    if (!transport) return -1;
    return read(transport->fd_out, buffer, len);
}
