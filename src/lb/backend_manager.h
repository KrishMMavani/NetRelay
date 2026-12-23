#ifndef BACKEND_MANAGER_H
#define BACKEND_MANAGER_H

#include <arpa/inet.h>
#include <stddef.h>
#include <stdint.h>
#define MAX_BACKENDS 64

typedef struct backend backend_t;
typedef struct backend_pool backend_pool_t;
typedef enum {
    BACKEND_HEALTHY,
    BACKEND_UNHEALTHY
}backend_health_t;

struct backend {
    char ip[INET6_ADDRSTRLEN];
    uint16_t port;
    backend_health_t health;
};

struct backend_pool {
    backend_t backends[MAX_BACKENDS];
    size_t count;
};

backend_pool_t *backend_pool_create(void);
void backend_pool_destroy(backend_pool_t *pool);
int backend_pool_add(backend_pool_t *pool, const char *ip, uint16_t port);
backend_t *backend_pool_get(backend_pool_t *pool, size_t index);
void backend_set_health(backend_t *backend, backend_health_t health);

#endif