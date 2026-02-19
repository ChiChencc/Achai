#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <sys/select.h>
#include <sys/time.h>
#include "mcp/transport/process_transport.h"
#include "utils/logger.h"

// Thread function to read stderr
static void* stderr_reader_thread(void* arg) {
    McpTransport* transport = (McpTransport*)arg;
    char buffer[1024];
    ssize_t bytes_read;

    // Set thread name for debugging
    #ifdef __linux__
    pthread_setname_np(pthread_self(), "mcp_stderr");
    #endif

    while ((bytes_read = read(transport->fd_err, buffer, sizeof(buffer) - 1)) > 0) {
        buffer[bytes_read] = '\0';
        
        // Log stderr output line by line if possible, or just chunk it
        char* start = buffer;
        char* end;
        while ((end = strchr(start, '\n')) != NULL) {
            *end = '\0';
            if (strlen(start) > 0) {
                LOG_W("[MCP STDERR] %s", start);
            }
            start = end + 1;
        }
        if (strlen(start) > 0) {
             LOG_W("[MCP STDERR] %s", start);
        }
    }
    return NULL;
}

McpTransport* mcp_transport_spawn(const char* command, char* const args[], const char* cwd, char* const env[]) {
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

        // Set cwd if provided
        if (cwd) {
            if (chdir(cwd) != 0) {
                fprintf(stderr, "Failed to change directory to '%s': %s\n", cwd, strerror(errno));
                exit(1);
            }
        }
        
        // Execute command
        if (env) {
             execvpe(command, args, env);
        } else {
             execvp(command, args);
        }
        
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
        
        // Initialize read buffer
        transport->read_buffer_pos = 0;
        transport->read_buffer_len = 0;
        
        // Start stderr reader thread
        if (pthread_create(&transport->stderr_thread, NULL, stderr_reader_thread, transport) != 0) {
            LOG_E("Failed to create stderr reader thread");
            // Proceed anyway, but stderr won't be logged
        }
        
        LOG_I("Spawned MCP server process %d: %s", pid, command);
        return transport;
    }
}

void mcp_transport_close(McpTransport* transport) {
    if (!transport) return;
    
    close(transport->fd_in);
    
    // Kill the process if it's still running
    kill(transport->pid, SIGTERM);
    
    // Wait for it to exit
    int status;
    waitpid(transport->pid, &status, 0);
    
    // Close read pipes to unblock any reads
    close(transport->fd_out);
    close(transport->fd_err);
    
    // Join the thread
    pthread_join(transport->stderr_thread, NULL);
    
    LOG_I("MCP server process %d terminated", transport->pid);
    
    free(transport);
}

ssize_t mcp_transport_write(McpTransport* transport, const void* data, size_t len) {
    if (!transport) return -1;
    return write(transport->fd_in, data, len);
}

ssize_t mcp_transport_read(McpTransport* transport, void* buffer, size_t len) {
    if (!transport) return -1;
    
    // If buffer has data, return it
    if (transport->read_buffer_pos < transport->read_buffer_len) {
        size_t available = transport->read_buffer_len - transport->read_buffer_pos;
        size_t to_copy = (len < available) ? len : available;
        memcpy(buffer, transport->read_buffer + transport->read_buffer_pos, to_copy);
        transport->read_buffer_pos += to_copy;
        return to_copy;
    }
    
    // Buffer empty, read from fd
    ssize_t n = read(transport->fd_out, transport->read_buffer, sizeof(transport->read_buffer));
    if (n <= 0) return n; // Error or EOF
    
    transport->read_buffer_len = n;
    transport->read_buffer_pos = 0;
    
    size_t to_copy = (len < (size_t)n) ? len : (size_t)n;
    memcpy(buffer, transport->read_buffer, to_copy);
    transport->read_buffer_pos += to_copy;
    
    return to_copy;
}

ssize_t mcp_transport_read_line(McpTransport* transport, char* buffer, size_t size, int timeout_ms) {
    if (!transport || !buffer || size == 0) return -1;
    
    size_t total_copied = 0;
    
    // Calculate deadline
    struct timeval start;
    gettimeofday(&start, NULL);
    long long end_ms = (start.tv_sec * 1000) + (start.tv_usec / 1000) + timeout_ms;
    
    while (total_copied < size - 1) {
        // 1. Drain existing buffer
        while (transport->read_buffer_pos < transport->read_buffer_len) {
            char c = transport->read_buffer[transport->read_buffer_pos++];
            buffer[total_copied++] = c;
            if (c == '\n') {
                buffer[total_copied] = '\0';
                return total_copied;
            }
            if (total_copied >= size - 1) {
                buffer[total_copied] = '\0';
                return total_copied;
            }
        }
        
        // 2. Buffer empty, need to read more.
        // Check timeout
        struct timeval now;
        gettimeofday(&now, NULL);
        long long current_ms = (now.tv_sec * 1000) + (now.tv_usec / 1000);
        long long remaining = end_ms - current_ms;
        
        if (remaining <= 0) {
             if (total_copied > 0) {
                buffer[total_copied] = '\0';
                return total_copied;
            }
            return 0; // Timeout
        }
        
        // 3. Select
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(transport->fd_out, &readfds);
        
        struct timeval tv;
        tv.tv_sec = remaining / 1000;
        tv.tv_usec = (remaining % 1000) * 1000;
        
        int ret = select(transport->fd_out + 1, &readfds, NULL, NULL, &tv);
        
        if (ret == -1) {
            if (errno == EINTR) continue;
            return -1;
        } else if (ret == 0) {
            // Timeout
            if (total_copied > 0) {
                buffer[total_copied] = '\0';
                return total_copied;
            }
            return 0;
        }
        
        // 4. Read into buffer
        ssize_t n = read(transport->fd_out, transport->read_buffer, sizeof(transport->read_buffer));
        if (n == -1) {
            if (errno == EINTR) continue;
            return -1;
        } else if (n == 0) {
            // EOF
            if (total_copied > 0) {
                buffer[total_copied] = '\0';
                return total_copied;
            }
            return 0;
        }
        
        transport->read_buffer_len = n;
        transport->read_buffer_pos = 0;
    }
    
    buffer[total_copied] = '\0';
    return total_copied;
}
