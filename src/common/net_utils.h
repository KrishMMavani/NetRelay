#ifndef NETRELAY_NET_UTILS_H
#define NETRELAY_NET_UTILS_H

#include <stddef.h>
#include <netinet/in.h>

/**
 * Set a file descriptor to non-blocking mode.
 * Returns 0 on success, -1 on error.
 */
int net_set_nonblocking(int fd);

/**
 * Enable SO_REUSEADDR on a socket.
 * Returns 0 on success, -1 on error.
 */
int net_set_reuseaddr(int fd);

/**
 * Format a sockaddr_in into "IP:port" string.
 */
void net_format_ip_port(const struct sockaddr_in *addr, char *buf, size_t len);

#endif /* NETRELAY_NET_UTILS_H */
