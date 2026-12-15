#ifndef LISTENER_H
#define LISTENER_H

#include <netinet/in.h>
#include "core/event_loop.h"

typedef enum {
    PROXY_MODE_L4_TCP,
    PROXY_MODE_L7_HTTP
}proxy_mode_t;

typedef void (*listener_accept_cb)(int client_fd, const struct  sockaddr_in *client_addr, proxy_mode_t mode, void *user_data);

typedef struct listener{
    int fd;
    proxy_mode_t mode;
    event_handler_t handler;
    event_loop_t *loop;
    listener_accept_cb on_accept;
    void *user_data;
}listener_t;

listener_t* listener_create(const char *bind_ip, uint16_t port, proxy_mode_t mode, listener_accept_cb on_accept, void *user_data);
int listener_start(listener_t *l, event_loop_t* event); // return 0 on succeed
void listener_destroy(listener_t* l);

#endif