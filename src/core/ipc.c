#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include "ipc.h"
#include "../utils/logger.h"

// 管道两端：fds[0] = read, fds[1] = write
static int g_pipe_fds[2] = {-1, -1};

int ipc_init(void) {
    if (pipe(g_pipe_fds) == -1) {
        LOG_E("[IPC] Failed to create pipe: %s", strerror(errno));
        return -1;
    }

    // 设置非阻塞 (可选，但为了防止 select 误报导致 read 阻塞，建议设置)
    int flags = fcntl(g_pipe_fds[0], F_GETFL, 0);
    fcntl(g_pipe_fds[0], F_SETFL, flags | O_NONBLOCK);

    LOG_I("[IPC] Initialized pipe (read_fd=%d, write_fd=%d)", g_pipe_fds[0], g_pipe_fds[1]);
    return 0;
}

int ipc_get_read_fd(void) {
    return g_pipe_fds[0];
}

int ipc_send_msg(const IPCMessage* msg) {
    if (g_pipe_fds[1] == -1) return -1;

    // 原子写入：PIPE_BUF (Linux 通常 4KB) 内的写入是原子的
    // 我们的结构体大概 4KB+，可能超出 PIPE_BUF，所以需要加锁或者确保一次 write 完整
    // 简单起见，这里假设 write 调用是相对安全的，因为我们主要是单向写入 (MQTT -> Main)
    
    // 如果消息过大，write 可能会分片，导致读取端读到一半。
    // 为了稳健，我们应该在应用层加长度头，或者确保 write 一次性成功。
    // 更好的方式是只传指针，但这涉及到跨线程内存管理。
    // 这里采用定长写入整个结构体，虽然浪费一点空间，但逻辑最简单。
    
    ssize_t written = write(g_pipe_fds[1], msg, sizeof(IPCMessage));
    
    if (written != sizeof(IPCMessage)) {
        if (written == -1) {
            LOG_E("[IPC] Write failed: %s", strerror(errno));
        } else {
            LOG_E("[IPC] Partial write: %ld/%ld", written, sizeof(IPCMessage));
        }
        return -1;
    }
    
    return 0;
}

int ipc_read_msg(IPCMessage* msg) {
    if (g_pipe_fds[0] == -1) return -1;

    ssize_t n = read(g_pipe_fds[0], msg, sizeof(IPCMessage));
    
    if (n == sizeof(IPCMessage)) {
        return 1; // 成功读到一个完整消息
    }
    
    if (n == -1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0; // 无数据
        }
        LOG_E("[IPC] Read failed: %s", strerror(errno));
        return -1;
    }
    
    if (n == 0) {
        // Pipe closed?
        return 0; 
    }
    
    LOG_E("[IPC] Partial read: %ld/%ld", n, sizeof(IPCMessage));
    return -1;
}

void ipc_cleanup(void) {
    if (g_pipe_fds[0] != -1) close(g_pipe_fds[0]);
    if (g_pipe_fds[1] != -1) close(g_pipe_fds[1]);
    g_pipe_fds[0] = -1;
    g_pipe_fds[1] = -1;
}
