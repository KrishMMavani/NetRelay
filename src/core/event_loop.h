#ifndef NETRELAY_EVENT_LOOP_H
#define NETRELAY_EVENT_LOOP_H

#include <stdint.h>
#include <sys/epoll.h>

typedef struct event_handler event_handler_t;

/**
 * Callback invoked when epoll reports readiness events for this handler.
 */
typedef void (*event_cb_fn)(event_handler_t *handler, uint32_t events);

struct event_handler {
    int          fd;
    event_cb_fn  cb;
    void        *user_data;
};

typedef struct {
    int                 epoll_fd;
    int                 max_events;
    struct epoll_event *events;
    int                 running;
} event_loop_t;

/**
 * Create and initialize an epoll-based event loop.
 */
event_loop_t *event_loop_create(int max_events);

/**
 * Destroy the event loop and release all resources.
 */
void event_loop_destroy(event_loop_t *loop);

/**
 * Register an FD and its handler with epoll.
 */
int event_loop_add(event_loop_t *loop, int fd, uint32_t events, event_handler_t *handler);

/**
 * Modify event interest flags for an already registered FD.
 */
int event_loop_mod(event_loop_t *loop, int fd, uint32_t events, event_handler_t *handler);

/**
 * Unregister an FD from epoll.
 */
int event_loop_del(event_loop_t *loop, int fd);

/**
 * Run the event loop. Blocks in epoll_wait until stopped or an error occurs.
 * timeout_ms: pass -1 to block indefinitely, or a positive ms value.
 * Returns 0 when cleanly stopped, -1 on fatal error.
 */
int event_loop_run(event_loop_t *loop, int timeout_ms);

/**
 * Stop a running event loop.
 */
void event_loop_stop(event_loop_t *loop);

#endif /* NETRELAY_EVENT_LOOP_H */
