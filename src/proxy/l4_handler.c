#define _GNU_SOURCE
#include "proxy/l4_handler.h"
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <unistd.h>

static void l4_on_close(connection_t *conn) {
    if(!conn) {
        return;
    }
    free(conn->proto_ctx);
    conn->proto_ctx = NULL;
}

static void l4_on_client(connection_t *conn, uint32_t events) {
    if(events & (EPOLLERR | EPOLLHUP)) {
        conn_manager_close_connection(conn->mgr, conn);
    }
}

static void l4_on_backend(connection_t *conn, uint32_t events) {
    l4_conn_ctx_t *ctx = conn->proto_ctx;
    if(!ctx) {
        return;
    }
    if(conn->state == CONN_STATE_CONNECTING) {
        int err = 0;
        socklen_t len = sizeof(err);
        if(getsockopt(conn->backend_fd, SOL_SOCKET, SO_ERROR, &err, &len) == -1){
            perror("getsockopt");
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if(err != 0) {
            fprintf(stderr, "connect failed %s\n", strerror(err));
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }

        conn->state = CONN_STATE_CONNECTED;
        if(event_loop_mod(conn->loop, conn->backend_fd, EPOLLIN, &conn->backend_handler) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        ctx->backend_events = EPOLLIN;
        printf("connection %llu connnected to backend\n", (unsigned long long)conn->id);
        return;
    }
    else if(conn->state == CONN_STATE_CONNECTED) {
        if(events & (EPOLLERR | EPOLLHUP)) {
            conn_manager_close_connection(conn->mgr, conn);
        }
    } 
}

int l4_handler_start(connection_t *conn, const char *backend_ip, uint16_t backend_port) {
    if(!conn || !backend_ip || conn->state == CONN_STATE_CLOSING) {
        return -1;
    }

    struct sockaddr_in backend_addr = {0};
    backend_addr.sin_family = AF_INET;
    backend_addr.sin_port = htons(backend_port);
    
    if(inet_pton(AF_INET, backend_ip, &backend_addr.sin_addr) == -1) {
            perror("inet_pton");
            return -1;
    }

    l4_conn_ctx_t *ctx;
    ctx = calloc(1, sizeof(*ctx));
    if(!ctx) {
        return -1;
    }
    buf_init(&ctx->c2b);
    buf_init(&ctx->b2c);

    ctx->client_events = EPOLLIN;
    int backend_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if(backend_fd == -1) {
        free(ctx);
        return -1;
    }
    int rc = connect(backend_fd, (struct sockaddr *)&backend_addr, sizeof(backend_addr));
    uint32_t init_events;
    if(rc == 0){
        conn->state = CONN_STATE_CONNECTED;
        init_events = EPOLLIN;
    }
    else if(rc == -1 && (errno == EINPROGRESS)) {
        conn->state = CONN_STATE_CONNECTING;
        init_events = EPOLLOUT;
    }
    else {
        perror("connnect");
        close(backend_fd);
        free(ctx);
        return -1;
    }
    ctx->backend_events = init_events;
    if(conn_attach_backend(conn, backend_fd, &backend_addr, ctx->backend_events) == -1) {
        close(backend_fd);
        free(ctx);
        return -1;
    }
    conn->proto_ctx = ctx;
    return 0;
}

const conn_protocol_ops_t *l4_handle_ops() {
    static conn_protocol_ops_t g_l4_ops;
    g_l4_ops.on_backend = l4_on_backend;
    g_l4_ops.on_client = l4_on_client;
    g_l4_ops.on_close = l4_on_close;

    return &g_l4_ops;
}