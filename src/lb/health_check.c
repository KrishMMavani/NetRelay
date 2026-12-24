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
        backend_set_health(p->backend, BACKEND_HEALTHY);
    }else {
        backend_set_health(p->backend, BACKEND_UNHEALTHY);
    }
    probe_close(p);
}

static void on_timer_tick(event_handler_t *handler, uint32_t events) {
    (void) events;
    health_checker_t *hc = handler->data;
    if(!hc || !hc->pool) {
        return;
    }
    uint64_t exp = 0;
    
    ssize_t n;

    while((n = read(hc->timer_fd, &exp, sizeof(exp))) > 0) {}
    if(n == -1) {
        if(errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            perror("read timerfd");
        }
    }
    for(size_t i = 0; i < hc->pool->count; i++) {
        health_probe_t *p = &hc->probes[i];
        backend_t *b = backend_pool_get(hc->pool, i);
        if(!b) {
            continue;
        }
        if(p->fd >= 0) {
            backend_set_health(b, BACKEND_UNHEALTHY);
            probe_close(p);
            continue;
        }

        struct sockaddr_in addr = {0};
        if(inet_pton(AF_INET, b->ip, &addr.sin_addr) != 1) {
            continue;
        }

        int fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        if(fd == -1) {
            perror("socket");
            continue;
        }

        addr.sin_port = htons(b->port);
        addr.sin_family = AF_INET;
        int rc = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
        if(rc == 0) {
            backend_set_health(b, BACKEND_HEALTHY);
            close(fd);
        } else if(rc == -1 && errno == EINPROGRESS) {
            p->fd = fd;
            p->backend = b;
            p->hc = hc;
            p->handler.fd = fd;
            p->handler.data = p;
            p->handler.cb = on_probe_event;
            if(event_loop_add(hc->loop, p->fd, EPOLLOUT, &p->handler) == -1) {
                close(fd);
                p->fd = -1;
            }
        } else {
            backend_set_health(b, BACKEND_UNHEALTHY);
            close(fd);
        }
    }
}

health_checker_t *health_checker_create(backend_pool_t *pool, int interval_sec) {
    if(!pool || interval_sec <= 0) {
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
    if(!hc || !loop || hc->timer_fd >= 0) {
        return -1;
    }
    hc->loop = loop;
    int fd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if(fd == -1) {
        perror("timerfd_create");
        return -1;
    }
    struct itimerspec spec = {0};
    spec.it_interval.tv_sec = hc->interval_sec;
    spec.it_value.tv_sec = hc->interval_sec;

    if(timerfd_settime(fd, 0, &spec, NULL) == -1) {
        perror("timer set");
        close(fd);
        return -1;
    }
    hc->timer_fd = fd;
    hc->timer_handler.fd = fd;
    hc->timer_handler.cb = on_timer_tick;
    hc->timer_handler.data = hc;
    if(event_loop_add(hc->loop, fd, EPOLLIN, &hc->timer_handler) == -1) {
        close(fd);
        hc->timer_fd = -1;
        hc->loop = NULL;
        return -1;
    }

    return 0;
}

void health_checker_destroy(health_checker_t *hc) {
    if (!hc) {
        return;
    }
    for(size_t i = 0; i < MAX_BACKENDS; i++) {
        probe_close(&hc->probes[i]);
    }
    if(hc->timer_fd >= 0) {
        if(hc->loop) {
            event_loop_del(hc->loop, hc->timer_fd);
        }
        close(hc->timer_fd);
        hc->timer_fd  = -1;
    }
    free(hc);
}