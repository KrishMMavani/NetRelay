#define _GNU_SOURCE
#include "event_loop.h"
#include "../common/log.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// provides an event-driven callback abstraction

event_loop_t *event_loop_create(int max_events)
{
    if (max_events <= 0) {
        max_events = 1024;
    }

    event_loop_t *loop = malloc(sizeof(*loop));
    if (!loop) {
        LOG_ERROR("Failed to allocate memory for event_loop");
        return NULL;
    }

    loop->epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    if (loop->epoll_fd == -1) {
        LOG_ERROR("Failed to create epoll instance: %s", strerror(errno));
        free(loop);
        return NULL;
    }

    loop->max_events = max_events;
    loop->events = calloc((size_t)max_events, sizeof(struct epoll_event));
    if (!loop->events) {
        LOG_ERROR("Failed to allocate epoll_event buffer");
        close(loop->epoll_fd);
        free(loop);
        return NULL;
    }

    loop->running = 0;
    return loop;
}

void event_loop_destroy(event_loop_t *loop)
{
    if (!loop) {
        return;
    }

    if (loop->epoll_fd >= 0) {
        close(loop->epoll_fd);
    }
    free(loop->events);
    free(loop);
}

int event_loop_add(event_loop_t *loop, int fd, uint32_t events, event_handler_t *handler)
{
    if (!loop || fd < 0 || !handler) {
        return -1;
    }

    struct epoll_event ev;
    ev.events = events;
    ev.data.ptr = handler;

    if (epoll_ctl(loop->epoll_fd, EPOLL_CTL_ADD, fd, &ev) == -1) {
        LOG_ERROR("epoll_ctl(ADD) failed on fd %d: %s", fd, strerror(errno));
        return -1;
    }
    return 0;
}

int event_loop_mod(event_loop_t *loop, int fd, uint32_t events, event_handler_t *handler)
{
    if (!loop || fd < 0 || !handler) {
        return -1;
    }

    struct epoll_event ev;
    ev.events = events;
    ev.data.ptr = handler;

    if (epoll_ctl(loop->epoll_fd, EPOLL_CTL_MOD, fd, &ev) == -1) {
        LOG_ERROR("epoll_ctl(MOD) failed on fd %d: %s", fd, strerror(errno));
        return -1;
    }
    return 0;
}

int event_loop_del(event_loop_t *loop, int fd)
{
    if (!loop || fd < 0) {
        return -1;
    }

    if (epoll_ctl(loop->epoll_fd, EPOLL_CTL_DEL, fd, NULL) == -1) {
        LOG_ERROR("epoll_ctl(DEL) failed on fd %d: %s", fd, strerror(errno));
        return -1;
    }
    return 0;
}

int event_loop_run(event_loop_t *loop, int timeout_ms)
{
    if (!loop) {
        return -1;
    }

    loop->running = 1;

    while (loop->running) {
        int n = epoll_wait(loop->epoll_fd, loop->events, loop->max_events, timeout_ms);
        if (n == -1) {
            if (errno == EINTR) {
                /* Interrupted by signal, continue */
                continue;
            }
            LOG_ERROR("epoll_wait failed: %s", strerror(errno));
            return -1;
        }

        for (int i = 0; i < n; i++) {
            event_handler_t *h = (event_handler_t *)loop->events[i].data.ptr;
            if (h && h->cb) {
                h->cb(h, loop->events[i].events);
            }
        }
    }

    return 0;
}

void event_loop_stop(event_loop_t *loop)
{
    if (loop) {
        loop->running = 0;
    }
}
