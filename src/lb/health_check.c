#define _GNU_SOURCE

#include "lb/health_check.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <unistd.h>

static void probe_close(health_probe_t *p) {
    if(!p || p->fd < 0) {
        return;
    }
    if(p->hc && p->hc->loop) {
        event_loop_del(p->hc->loop, p->fd);
    }
    close(p->fd);
    p->fd = -1;
}

static void on_probe_event(event_handler_t *handler, uint32_t events) {
    (void) events;
    health_probe_t *p = handler->data;
    if(!p || !p->backend) {
        return;
    }
    int err= 0;
    socklen_t len = sizeof(err);

    if(getsockopt(p->fd, SOL_SOCKET, SO_ERROR, &err, &len) == 0 && err == 0) {
        backend_set_health(p->backend, BACKEND_UNHEALTHY);
    }
    probe_close(p);
}

static void on_timer_tick(event_handler_t *handler, uint32_t events) {
    (void) events;
    

}

health_checker_t *health_checker_create(backend_pool_t *pool, int interval_sec) {
    if(!pool && interval_sec <= 0) {
        return NULL;
    }
    health_checker_t *hc;
    hc = calloc(1, sizeof(*hc));
    if(!hc) {
        fprintf(stderr, "Memory allocation failed\n");
        return NULL;
    }
    hc->pool = pool;
    hc->interval_sec = interval_sec;
    hc->timer_fd = -1;

    for(int i = 0; i < MAX_BACKENDS; i++) {
        hc->probes[i].fd = -1;
    }
    return hc;
}

int health_checker_start(health_checker_t *hc, event_loop_t *loop) {

}