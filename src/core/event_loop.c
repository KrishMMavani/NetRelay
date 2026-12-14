#include "core/event_loop.h"
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>

event_loop_t *event_loop_create(void){
    event_loop_t *loop;
    loop = calloc(1, sizeof(*loop));
    if(loop == NULL){
        fprintf(stderr, "Memory allocation failed");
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

void event_loop_destroy(event_loop_t *loop){
    if (!loop) return;
    if (loop->epoll_fd >= 0){
        close(loop->epoll_fd);
    }
    free(loop);
}