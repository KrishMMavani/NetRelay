#define _GNU_SOURCE

#include "core/listener.h"
#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <arpa/inet.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void listener_event_cb(event_handler_t *handler, uint32_t events) {
    listener_t* l = handler->data;
    if(!l){
        return;
    }
    if(events & (EPOLLERR | EPOLLHUP)){
        fprintf(stderr, "Listener error/HUP on fd %d\n", l->fd);
        return;
    }
    if(!(events & EPOLLIN)) {
        return;
    }

    while(1) {
        struct sockaddr_in client_addr = {0};
        socklen_t addr_len = sizeof(client_addr);
        int client_fd = accept4(l->fd, (struct sockaddr *)&client_addr, &addr_len, SOCK_NONBLOCK | SOCK_CLOEXEC);

        if(client_fd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break; /* Queue empty — normal exit from drain loop */
            }
            if (errno == EINTR || errno == ECONNABORTED) {
                continue; /* Interrupted or client aborted mid-handshake — keep draining */
            }
            if (errno == EMFILE || errno == ENFILE) {
                fprintf(stderr, "Too many open files\n");
                break;
            }
            perror("accept4");
            break;
        }
        if(l->on_accept) {
            l->on_accept(client_fd, &client_addr, l->mode, l->user_data);
        }else {
            close(client_fd);
        }
    }
}

listener_t* listener_create(const char *bind_ip, uint16_t port, proxy_mode_t mode, listener_accept_cb on_accept, void *user_data) {
    listener_t *l;
    l = calloc(1, sizeof(*l));
    if(l == NULL) {
        fprintf(stderr, "Memory allocation failed");
        return NULL;
    }
    l->fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if(l->fd == -1) {
        perror("socket");
        free(l);
        return NULL;
    }
    
    // reuse address enabled
    int opt = 1; 
    if(setsockopt(l->fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
        perror("setsockopt");
    }

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if(bind_ip == NULL || strcmp(bind_ip, "0.0.0.0") == 0 || bind_ip[0] == '\0') {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    }else {
        int ret = inet_pton(AF_INET, bind_ip, &addr.sin_addr);
        if(ret <= 0){
            if(ret == 0){
                fprintf(stderr, "Invalid IPv4 format");
            }else {
                perror("inet_pton");
            }
            close(l->fd);
            free(l);
            return NULL;
        }
    }
    
    l->mode = mode;

    if(bind(l->fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(l->fd);
        free(l);
        return NULL;
    }

    if(listen(l->fd, 1024) == -1) {
        perror("listen"); 
        close(l->fd);
        free(l);
        return NULL;
    }

    l->handler.fd = l->fd;
    l->handler.data = l;
    l->handler.cb = listener_event_cb;
    l->on_accept = on_accept;
    l->loop = NULL;
    l->user_data = user_data;
    return l;
}

int listener_start(listener_t* l, event_loop_t* loop) {
    if(!l || !loop) {
        return -1;
    }
    if(event_loop_add(loop, l->fd, EPOLLIN, &l->handler) == -1) {
        perror("event_loop_add");
        l->loop = NULL;
        return -1;
    }
    l->loop = loop;
    return 0;
} 

void listener_destroy(listener_t* l) {
    if(!l) {
        return;
    }
    if (l->loop && l->fd >= 0) {
        event_loop_del(l->loop, l->fd);
    }
    if(l->fd >= 0) {
        close(l->fd);
    }
    free(l);
}