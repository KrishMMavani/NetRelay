#include "lb/backend_manager.h"
#include <stdio.h>
#include <stdlib.h>

backend_pool_t *backend_pool_create(void) {
    backend_pool_t *pool;
    pool = calloc(1, sizeof(*pool));
    if(!pool) {
        fprintf(stderr, "Memory Allocation Problem\n");
        return NULL;
    }
    pool->count = 0;
    return pool;
}

void backend_pool_destroy(backend_pool_t *pool) {
    if(!pool) {
        return;
    }
    free(pool);
}

int backend_pool_add(backend_pool_t* pool, const char *ip, uint16_t port) {
    if(!pool || !ip || port == 0 || pool->count >= MAX_BACKENDS) {
        return -1;
    }
    
    struct in_addr tmp;
    if(inet_pton(AF_INET, ip, &tmp) != 1) {
        return -1;
    }

    backend_t *b = &pool->backends[pool->count];
    b->port = port;
    b->health = BACKEND_HEALTHY;
    snprintf(b->ip, sizeof(b->ip), "%s", ip);
    pool->count++;
    return 0;
}

backend_t *backend_pool_get(backend_pool_t *pool, size_t index) {
    if(!pool || index >= pool->count) {
        return NULL;
    }
    return &pool->backends[index];
}

void backend_set_health(backend_t *backend, backend_health_t health) {
    if(!backend) {
        return;
    }
    if(backend->health != health) {
        printf("IP: %s\t Port: %u\t Health: %s\n", backend->ip, backend->port, backend->health == BACKEND_HEALTHY ? "HEALTHY" : "NOT_HEALTHY");
        backend->health = health;
    }
}