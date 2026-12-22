#ifndef EVENT_LOOP_H
#define EVENT_LOOP_H

#include <stdint.h>
#include <sys/epoll.h>


#define MAX_EVENTS 1024

typedef void (*event_loop_post_cb)(void *user_data);

typedef struct{
    int epoll_fd;
    int running;
    struct epoll_event events[MAX_EVENTS];
    event_loop_post_cb post_cb;
    void *post_data;
} event_loop_t;

typedef struct event_handler event_handler_t;

typedef void (*event_cb_fn)(event_handler_t *handler, uint32_t events);

struct event_handler {
    int fd;
    event_cb_fn cb;
    void *data;
};

event_loop_t *event_loop_create(void);
void event_loop_destroy(event_loop_t *loop);
int event_loop_add(event_loop_t* loop, int fd, uint32_t events, event_handler_t *handler); // on success return 0
int event_loop_del(event_loop_t* loop, int fd); // on success return 0
int event_loop_mod(event_loop_t* loop, int fd, uint32_t events, event_handler_t *handler); // on success return 0
// we can put the last argument as epoll_data_t *data, but doing this would hurt us leter in event_loop_run() regarding which callback function should I call for this fd/
// this way, event_loop will be dependent on many others...but our design is such that...event_loop has only idea of epoll, nothing else

// that is why we have created event_handler structure

void event_loop_set_post_cb(event_loop_t *loop, event_loop_post_cb cb, void *user_data);

int event_loop_run(event_loop_t* loop,int timeout); // on success return 0
void event_loop_stop(event_loop_t* loop);

#endif