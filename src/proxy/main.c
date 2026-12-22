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

static event_loop_t *g_loop = NULL;
static void handle_signal(int sig) {
    (void)sig;
    if (g_loop) {
        event_loop_stop(g_loop);
    }
}

static void on_client_accept(int client_fd, const struct sockaddr_in *client_addr, proxy_mode_t mode, void *user_data) {
    char ip_str[INET_ADDRSTRLEN];
    if(inet_ntop(AF_INET, &(client_addr->sin_addr), ip_str, INET_ADDRSTRLEN) == NULL) {
        perror("inet_ntop");
        close(client_fd);
        return;
    }
    uint16_t port = ntohs(client_addr->sin_port);

    printf("IP : %s, Port : %d\n", ip_str, port);
    conn_manager_t *mgr = user_data;
    connection_t *conn = conn_manager_new_connection(mgr, client_fd, client_addr, mode, l4_handle_ops());
    if (!conn) {
        close(client_fd);
        return;
    }
    if(l4_handler_start(conn, "127.0.0.1", 8081) == -1) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }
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
    if(!mgr){
        event_loop_destroy(g_loop);
        return 1;
    }

    listener_t *l = listener_create("127.0.0.1", 8080, PROXY_MODE_L4_TCP,
                                    on_client_accept, mgr);
    if (!l) {
        conn_manager_destroy(mgr);
        event_loop_destroy(g_loop);
        return 1;
    }
    if (listener_start(l, g_loop) == -1) {
        listener_destroy(l);
        conn_manager_destroy(mgr);
        event_loop_destroy(g_loop);
        return 1;
    }
    printf("Listening on 127.0.0.1:8080...\n");
    int rc = event_loop_run(g_loop, -1);
    listener_destroy(l);
    conn_manager_destroy(mgr);
    event_loop_destroy(g_loop);
    g_loop = NULL;
    return (rc == -1) ? 1 : 0;
}