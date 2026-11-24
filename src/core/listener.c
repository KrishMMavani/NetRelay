#define _GNU_SOURCE
#include "listener.h"
#include "../common/log.h"
#include "../common/net_utils.h"

#include <arpa/inet.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void listener_event_cb(event_handler_t *handler, uint32_t events)
{
    listener_t *l = (listener_t *)handler->user_data;
    if (!l) {
        return;
    }

    if (events & (EPOLLERR | EPOLLHUP)) {
        LOG_ERROR("Error or HUP event on listener fd %d", l->fd);
        return;
    }

    if (!(events & EPOLLIN)) {
        return;
    }

    /* Accept all pending connections in the listen queue */
    while (1) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);
        memset(&client_addr, 0, sizeof(client_addr));

        int client_fd = accept4(l->fd, (struct sockaddr *)&client_addr, &addr_len,
                                SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (client_fd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                /* Drained all pending connection attempts */
                break;
            }
            if (errno == EINTR) {
                continue;
            }
            if (errno == EMFILE || errno == ENFILE) {
                LOG_WARN("Process or system out of file descriptors");
                break;
            }
            if (errno == ECONNABORTED) {
                /* Client sent RST before accept finished */
                continue;
            }
            LOG_ERROR("accept4 error: %s", strerror(errno));
            break;
        }

        if (l->on_accept) {
            l->on_accept(client_fd, &client_addr, l->mode, l->user_data);
        } else {
            close(client_fd);
        }
    }
}

listener_t *listener_create(const char *bind_ip,
                           uint16_t port,
                           proxy_mode_t mode,
                           listener_accept_cb on_accept,
                           void *user_data)
{
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd == -1) {
        LOG_ERROR("Failed to create listener socket: %s", strerror(errno));
        return NULL;
    }

    if (net_set_reuseaddr(fd) == -1) {
        LOG_WARN("Failed to set SO_REUSEADDR on listener socket: %s", strerror(errno));
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (bind_ip == NULL || strcmp(bind_ip, "0.0.0.0") == 0 || strlen(bind_ip) == 0) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else {
        if (inet_pton(AF_INET, bind_ip, &addr.sin_addr) != 1) {
            LOG_ERROR("Invalid bind IP address '%s'", bind_ip);
            close(fd);
            return NULL;
        }
    }

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        LOG_ERROR("Failed to bind to %s:%u: %s", bind_ip ? bind_ip : "0.0.0.0", port, strerror(errno));
        close(fd);
        return NULL;
    }

    if (listen(fd, 1024) == -1) {
        LOG_ERROR("Failed to listen on socket: %s", strerror(errno));
        close(fd);
        return NULL;
    }

    listener_t *l = malloc(sizeof(*l));
    if (!l) {
        LOG_ERROR("Failed to allocate listener structure");
        close(fd);
        return NULL;
    }

    l->fd = fd;
    l->mode = mode;
    l->on_accept = on_accept;
    l->user_data = user_data;
    l->loop = NULL;

    l->handler.fd = fd;
    l->handler.cb = listener_event_cb;
    l->handler.user_data = l;

    char addr_str[64];
    net_format_ip_port(&addr, addr_str, sizeof(addr_str));
    LOG_INFO("Listener created on %s (mode: %s)",
             addr_str,
             mode == PROXY_MODE_L4_TCP ? "L4_TCP" : "L7_HTTP");

    return l;
}

int listener_start(listener_t *l, event_loop_t *loop)
{
    if (!l || !loop) {
        return -1;
    }

    l->loop = loop;
    if (event_loop_add(loop, l->fd, EPOLLIN, &l->handler) == -1) {
        LOG_ERROR("Failed to register listener fd %d with event loop", l->fd);
        return -1;
    }

    LOG_INFO("Listener on fd %d registered with event loop", l->fd);
    return 0;
}

void listener_destroy(listener_t *l)
{
    if (!l) {
        return;
    }

    if (l->loop && l->fd >= 0) {
        event_loop_del(l->loop, l->fd);
    }

    if (l->fd >= 0) {
        close(l->fd);
    }

    free(l);
}
