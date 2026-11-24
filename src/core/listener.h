#ifndef NETRELAY_LISTENER_H
#define NETRELAY_LISTENER_H

#include "event_loop.h"
#include <netinet/in.h>

typedef enum {
    PROXY_MODE_L4_TCP,
    PROXY_MODE_L7_HTTP
} proxy_mode_t;

typedef struct listener listener_t;

/**
 * Callback invoked when a new client connection has been accepted.
 * client_fd: Non-blocking client socket.
 * client_addr: Client network address.
 * mode: Configured proxy mode for this listener.
 * user_data: User-defined context pointer.
 */
typedef void (*listener_accept_cb)(int client_fd,
                                   const struct sockaddr_in *client_addr,
                                   proxy_mode_t mode,
                                   void *user_data);

struct listener {
    int                 fd;
    proxy_mode_t        mode;
    event_handler_t     handler;
    listener_accept_cb  on_accept;
    void               *user_data;
    event_loop_t       *loop;
};

/**
 * Create a new listening socket bound to the specified IP and port.
 * Does not register with the event loop yet.
 */
listener_t *listener_create(const char *bind_ip,
                           uint16_t port,
                           proxy_mode_t mode,
                           listener_accept_cb on_accept,
                           void *user_data);

/**
 * Register the listener with the event loop and begin accepting connections.
 */
int listener_start(listener_t *l, event_loop_t *loop);

/**
 * Stop listening, unregister from event loop, and close socket.
 */
void listener_destroy(listener_t *l);

#endif /* NETRELAY_LISTENER_H */
