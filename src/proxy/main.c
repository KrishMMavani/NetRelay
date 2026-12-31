#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include "core/event_loop.h"
#include <unistd.h>
#include <string.h>
#include "core/listener.h"
#include <arpa/inet.h>
#include <signal.h>
#include <sys/socket.h>
#include "core/connection.h"
#include <errno.h>
#include "proxy/l4_handler.h"
#include "proxy/l7_handler.h"
#include "lb/load_balancer.h"
#include "lb/health_check.h"

static event_loop_t *g_loop = NULL;
static void handle_signal(int sig) {
    (void)sig;
    if (g_loop) {
        event_loop_stop(g_loop);
    }
}

typedef struct {
    conn_manager_t  *mgr;
    load_balancer_t *lb;
} proxy_ctx_t;

static void on_client_accept(int client_fd, const struct sockaddr_in *client_addr, proxy_mode_t mode, void *user_data) {
    char ip_str[INET_ADDRSTRLEN];
    if(inet_ntop(AF_INET, &(client_addr->sin_addr), ip_str, INET_ADDRSTRLEN) == NULL) {
        perror("inet_ntop");
        close(client_fd);
        return;
    }
    uint16_t port = ntohs(client_addr->sin_port);

    printf("IP : %s, Port : %d\n", ip_str, port);

    proxy_ctx_t *app = user_data;
    if (mode == PROXY_MODE_L7_HTTP) {
        connection_t *conn = conn_manager_new_connection(app->mgr, client_fd, client_addr, mode, l7_handle_ops());
        if (!conn) {
            close(client_fd);
            return;
        }
        if (l7_handler_start(conn, app->lb) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        printf("Accepted L7 conn #%llu\n", (unsigned long long)conn->id);
        return;
    }

    backend_t *b = lb_select_backend(app->lb);
    if(!b) {
        printf("No Healthy Backend\n");
        close(client_fd);
        return;
    }

    connection_t *conn = conn_manager_new_connection(app->mgr, client_fd, client_addr, mode, l4_handle_ops());
    if (!conn) {
        close(client_fd);
        return;
    }
    if(l4_handler_start(conn, b->ip, b->port) == -1) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }
    printf("Routing conn #%llu -> %s:%u\n", (unsigned long long)conn->id, b->ip, b->port);
}

int main(void) {
    struct sigaction sa = {0};
    sa.sa_handler = handle_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
    printf("NetRelay Starting\n");
    g_loop = event_loop_create();
    if (!g_loop) {
        return 1;
    }
    conn_manager_t* mgr = conn_manager_create(g_loop);
    backend_pool_t *pool = backend_pool_create();
    backend_pool_add(pool, "127.0.0.1", 8081);
    backend_pool_add(pool, "127.0.0.1", 8082);
    health_checker_t *hc = health_checker_create(pool, 2);
    health_checker_start(hc, g_loop);
    load_balancer_t *lb = lb_create(pool);
    proxy_ctx_t app = { .mgr = mgr, .lb = lb };

    if(!mgr){
        lb_destroy(lb);
        health_checker_destroy(hc);
        backend_pool_destroy(pool);
        event_loop_destroy(g_loop);
        return 1;
    }

    listener_t *l = listener_create("127.0.0.1", 8080, PROXY_MODE_L4_TCP,
                                    on_client_accept, &app);
    if (!l) {
        conn_manager_destroy(mgr);
        lb_destroy(lb);
        health_checker_destroy(hc);
        backend_pool_destroy(pool);
        event_loop_destroy(g_loop);
        return 1;
    }
    if (listener_start(l, g_loop) == -1) {
        listener_destroy(l);
        conn_manager_destroy(mgr);
        lb_destroy(lb);
        health_checker_destroy(hc);
        backend_pool_destroy(pool);
        event_loop_destroy(g_loop);
        
        return 1;
    }
    listener_t *l7 = listener_create("127.0.0.1", 8083, PROXY_MODE_L7_HTTP,
                                     on_client_accept, &app);
    if (!l7) {
        listener_destroy(l);
        conn_manager_destroy(mgr);
        lb_destroy(lb);
        health_checker_destroy(hc);
        backend_pool_destroy(pool);
        event_loop_destroy(g_loop);
        return 1;
    }
    if (listener_start(l7, g_loop) == -1) {
        listener_destroy(l7);
        listener_destroy(l);
        conn_manager_destroy(mgr);
        lb_destroy(lb);
        health_checker_destroy(hc);
        backend_pool_destroy(pool);
        event_loop_destroy(g_loop);
        return 1;
    }
    printf("Listening L4 on 127.0.0.1:8080 and L7 HTTP on 127.0.0.1:8083...\n");
    int rc = event_loop_run(g_loop, -1);
    listener_destroy(l7);
    listener_destroy(l);
    conn_manager_destroy(mgr);
    lb_destroy(lb);
    health_checker_destroy(hc);
    backend_pool_destroy(pool);
    event_loop_destroy(g_loop);
    g_loop = NULL;
    return (rc == -1) ? 1 : 0;
}