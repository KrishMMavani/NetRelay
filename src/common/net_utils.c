#define _GNU_SOURCE
#include "net_utils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/socket.h>

// by default the socket are blocking, this function sets the fd to non blocking.

int net_set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        return -1;
    }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        return -1;
    }
    return 0;
}

// The kernel allows our process to re-bind to the same port even if sockets are lingering in TIME_WAIT.

int net_set_reuseaddr(int fd)
{
    int opt = 1;
    return setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
}

void net_format_ip_port(const struct sockaddr_in *addr, char *buf, size_t len)
{
    char ip[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip)) == NULL) {
        snprintf(buf, len, "unknown:%u", ntohs(addr->sin_port));
        return;
    }
    snprintf(buf, len, "%s:%u", ip, ntohs(addr->sin_port));
}
