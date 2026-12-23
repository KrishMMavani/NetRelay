#ifndef LOAD_BALANCER_H
#define LOAD_BALANCER_H

#include "lb/backend_manager.h"
#include <stdlib.h>

typedef struct load_balancer load_balancer_t;

struct load_balancer {
    backend_pool_t *pool;
    size_t next_idx;
};

load_balancer_t *lb_create(backend_pool_t *pool);
void lb_destroy(load_balancer_t *lb);
backend_t *lb_select_backend(load_balancer_t *lb);

#endif