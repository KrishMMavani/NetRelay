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

static void echo_on_client(connection_t *conn, uint32_t events) {
    if(events & (EPOLLERR | EPOLLHUP)) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }
    if(events & EPOLLIN) {
        char buf[4096];
        ssize_t n = recv(conn->client_fd, buf, sizeof(buf), 0);
        if(n > 0) {
            if(send(conn->client_fd, buf, (size_t)n, MSG_NOSIGNAL) == -1) {
                if(errno != EAGAIN && errno != EWOULDBLOCK){
                    conn_manager_close_connection(conn->mgr, conn);
                    return;
                }
            }
        }else if(n == 0){
            printf("Conn %llu closed\n", (unsigned long long)conn->id);
            conn_manager_close_connection(conn->mgr, conn);
        }else if(n == -1) {
            if(errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                perror("recv");
                conn_manager_close_connection(conn->mgr, conn);
            }
        }
    }
}

static void echo_on_backend(connection_t *conn, uint32_t events) {
    (void)conn;
    (void)events;
}

static void echo_on_close(connection_t *conn) {
    printf("cleaning up conn %llu\n", (unsigned long long)conn->id);
    // conn_manager_destroy(conn->mgr);
}

static event_loop_t *g_loop = NULL;
static void handle_signal(int sig) {
    (void)sig;
    if (g_loop) {
        event_loop_stop(g_loop);
    }
}

static const conn_protocol_ops_t g_echo_ops = {
    .on_client  = echo_on_client,
    .on_backend = echo_on_backend,
    .on_close   = echo_on_close
};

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
    connection_t *conn = conn_manager_new_connection(mgr, client_fd, client_addr, mode, &g_echo_ops);
    if (!conn) {
        close(client_fd);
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

    listener_t *l = listener_create("0.0.0.0", 8080, PROXY_MODE_L4_TCP,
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
    printf("Listening on 0.0.0.0:8080...\n");
    int rc = event_loop_run(g_loop, -1);
    listener_destroy(l);
    conn_manager_destroy(mgr);
    event_loop_destroy(g_loop);
    g_loop = NULL;
    return (rc == -1) ? 1 : 0;
}