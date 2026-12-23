#ifndef HEALTH_CHECK_H
#define HEALTH_CHECK_H

#include "lb/backend_manager.h"
#include "core/event_loop.h"

typedef struct health_probe health_probe_t;
typedef struct health_checker health_checker_t;

// for tracking health per backend
struct health_probe {
    int fd;
    backend_t *backend;
    health_checker_t *hc;
    event_handler_t handler;
};

// for tracking whole pool of backends
struct health_checker {
    event_loop_t* loop;
    backend_pool_t* pool;
    int timer_fd;
    int interval_sec;
    event_handler_t timer_handler;
    health_probe_t probes[MAX_BACKENDS];
};

health_checker_t *health_checker_create(backend_pool_t *pool, int interval_sec);
int health_checker_start(health_checker_t *hc, event_loop_t *loop);
void health_checker_destroy(health_checker_t *hc);

#endif