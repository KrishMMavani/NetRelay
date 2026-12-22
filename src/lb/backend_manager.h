#ifndef BACKEND_MANAGER_H
#define BACKEND_MANAGER_H

#define MAX_BACKENDS 64
#include <arpa/inet.h>
#include <stddef.h>
#include <stdint.h>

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
    backend_t backend[MAX_BACKENDS];
    size_t count;
};

backend_pool_t backend_pool_create(void);

#endif