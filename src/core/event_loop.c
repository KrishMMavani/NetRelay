#include "core/event_loop.h"
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>

event_loop_t *event_loop_create(void){
    event_loop_t *loop;
    loop = calloc(1, sizeof(*loop));
    if(loop == NULL){
        fprintf(stderr, "Memory allocation failed\n");
        return NULL;
    }
    loop->epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    if(loop->epoll_fd == -1)
    {
        perror("epoll_create1");
        free(loop);
        return NULL;
    }
    printf("event loop is created\n");
    return loop;
}

void event_loop_set_post_cb(event_loop_t *loop, event_loop_post_cb cb, void *user_data) {
    if(!loop) {
        return;
    }
    loop->post_cb = cb;
    loop->post_data = user_data;
}

void event_loop_destroy(event_loop_t *loop){
    if (!loop) return;
    if (loop->epoll_fd >= 0){
        close(loop->epoll_fd);
    }
    free(loop);
}

int event_loop_add(event_loop_t* loop, int fd, uint32_t events, event_handler_t *handler) {
    if(!loop || fd < 0 || !handler){
        return -1;
    }
    // epoll_ctl(int epfd, int op, int fd, struct epoll_event *_Nullable event);
    // epfd from loop, op -> EPOLL_CTL_ADD, fd, ev

    struct epoll_event ev = {0};
    ev.events = events;
    ev.data.ptr = handler;

    int add = epoll_ctl(loop->epoll_fd, EPOLL_CTL_ADD, fd, &ev);
    if(add == -1)
    {
        perror("epoll_ctl_add");
        return -1;
    }
    return 0;
}

int event_loop_mod(event_loop_t* loop, int fd, uint32_t events, event_handler_t *handler) {
    if(!loop || fd < 0 || !handler){
        return -1;
    }
    struct epoll_event ev = {0};
    ev.events = events;
    ev.data.ptr = handler;

    int mod = epoll_ctl(loop->epoll_fd, EPOLL_CTL_MOD, fd, &ev);
    if(mod == -1)
    {
        perror("epoll_ctl_mod");
        return -1;
    }
    return 0;
}

int event_loop_del(event_loop_t* loop, int fd) {
    if(!loop || fd < 0){
        return -1;
    }
    int del = epoll_ctl(loop->epoll_fd, EPOLL_CTL_DEL, fd, NULL);
    if(del == -1) {
        perror("epoll_ctl_del");
        return -1;
    }
    return 0;
}

int event_loop_run(event_loop_t* loop, int timeout) {
    if(!loop){
        return -1;
    }
    loop->running = 1;

    while(loop->running){
    int n = epoll_wait(loop->epoll_fd, loop->events, MAX_EVENTS, timeout);
        if(n == -1) {
            if(errno == EINTR) {
                continue;
            }else{
                perror("epoll_wait"); 
                return -1;
            }
        }
        for(int i = 0; i < n; i++) {
            event_handler_t* h = loop->events[i].data.ptr;
            if(h && h->cb){
                h->cb(h, loop->events[i].events);
            }
        }
        if(loop->post_cb != NULL) {
            loop->post_cb(loop->post_data);
        }
    }
    return 0;
}

void event_loop_stop(event_loop_t* loop) {
    if(!loop){
        return;
    }
    if(loop->running){
        loop->running = 0;
    }
}