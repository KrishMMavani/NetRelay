#include "lb/load_balancer.h"
#include <stdlib.h>
#include <stdio.h>

load_balancer_t *lb_create(backend_pool_t *pool) {
    if(!pool) {
        return NULL;
    }
    load_balancer_t *lb;
    lb = calloc(1, sizeof(*lb));
    if(!lb) {
        fprintf(stderr, "Memory allocation failed\n");
        return NULL;
    }
    lb->pool = pool;
    lb->next_idx = 0;

    return lb;
}

void lb_destroy(load_balancer_t *lb) {
    if(!lb) {
        return;
    }
    free(lb);
}

backend_t *lb_select_backend(load_balancer_t *lb) {
    if(!lb || !lb->pool) {
        return NULL;
    }
    size_t count = lb->pool->count;
    if(count == 0) {
        return NULL;
    }
    for(size_t i = 0; i < count; i++) {
        size_t idx = (lb->next_idx + i) % count;
        backend_t *b = backend_pool_get(lb->pool, idx);

        if(b && b->health == BACKEND_HEALTHY) {
            lb->next_idx = (idx + 1) % count;
            return b;
        }
    }
    return NULL;
}