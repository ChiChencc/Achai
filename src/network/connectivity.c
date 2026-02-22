#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include "network/connectivity.h"
#include "utils/logger.h"

#define CHECK_HOST "www.baidu.com"
#define CHECK_PORT "80"
#define CHECK_TIMEOUT_SEC 3

int check_internet_connection(void) {
    struct addrinfo hints, *res;
    int sockfd;
    int status;

    LOG_I("Checking network connectivity...");

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC; // IPv4 or IPv6
    hints.ai_socktype = SOCK_STREAM;

    // 1. Resolve Hostname (DNS Check)
    if ((status = getaddrinfo(CHECK_HOST, CHECK_PORT, &hints, &res)) != 0) {
        LOG_E("Network Check Failed: DNS resolution for %s failed: %s", CHECK_HOST, gai_strerror(status));
        return -1;
    }

    // 2. Try to connect (Connectivity Check)
    sockfd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sockfd == -1) {
        LOG_E("Network Check Failed: Could not create socket: %s", strerror(errno));
        freeaddrinfo(res);
        return -1;
    }

    // Set non-blocking mode for timeout handling
    int flags = fcntl(sockfd, F_GETFL, 0);
    fcntl(sockfd, F_SETFL, flags | O_NONBLOCK);

    status = connect(sockfd, res->ai_addr, res->ai_addrlen);
    
    if (status == -1) {
        if (errno == EINPROGRESS) {
            fd_set write_fds;
            FD_ZERO(&write_fds);
            FD_SET(sockfd, &write_fds);

            struct timeval timeout;
            timeout.tv_sec = CHECK_TIMEOUT_SEC;
            timeout.tv_usec = 0;

            int select_ret = select(sockfd + 1, NULL, &write_fds, NULL, &timeout);
            if (select_ret > 0) {
                // Socket is writable, check for error
                int so_error;
                socklen_t len = sizeof(so_error);
                getsockopt(sockfd, SOL_SOCKET, SO_ERROR, &so_error, &len);
                if (so_error == 0) {
                    status = 0; // Connected successfully
                } else {
                    LOG_E("Network Check Failed: Connection error: %s", strerror(so_error));
                    status = -1;
                }
            } else if (select_ret == 0) {
                LOG_E("Network Check Failed: Connection timed out after %d seconds", CHECK_TIMEOUT_SEC);
                status = -1;
            } else {
                LOG_E("Network Check Failed: Select error: %s", strerror(errno));
                status = -1;
            }
        } else {
            LOG_E("Network Check Failed: Connect error: %s", strerror(errno));
            status = -1;
        }
    }

    // Restore blocking mode (optional, as we close socket anyway)
    // fcntl(sockfd, F_SETFL, flags);

    close(sockfd);
    freeaddrinfo(res);

    if (status == 0) {
        LOG_I("Network Check Passed: Connected to %s", CHECK_HOST);
        return 0;
    } else {
        return -1;
    }
}
