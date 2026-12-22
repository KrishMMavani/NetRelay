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

static int l4_check_half_close(connection_t *conn) {
    l4_conn_ctx_t *ctx = conn->proto_ctx;
    if(!ctx) {
        return -1;
    }

    // client is done sending, half-close backend's write side

    if(conn->state == CONN_STATE_CONNECTED && ctx->client_eof && buf_len(&ctx->c2b) == 0 && !ctx->backend_shut_wr) {
        if(shutdown(conn->backend_fd, SHUT_WR) == -1) {
            if(errno != ENOTCONN) {
                perror("shutdown");
                conn_manager_close_connection(conn->mgr, conn);
                return 1;
            }
        }
        ctx->backend_shut_wr = 1;
    }

    // backend is done sending, half-close client's write side

    if(conn->state == CONN_STATE_CONNECTED && ctx->backend_eof && buf_len(&ctx->b2c) == 0 && !ctx->client_shut_wr) {
        if(shutdown(conn->client_fd, SHUT_WR) == -1) {
            if(errno != ENOTCONN) {
                perror("shutdown");
                conn_manager_close_connection(conn->mgr, conn);
                return 1;
            }
        }
        ctx->client_shut_wr = 1;
    }

    // both direction completely done -> full close

    if(ctx->client_eof && buf_len(&ctx->c2b) == 0 && ctx->backend_eof && buf_len(&ctx->b2c) == 0) {
        conn_manager_close_connection(conn->mgr, conn);
        return 1;
    }
    return 0;
}

static int l4_update_events(connection_t *conn) {
    l4_conn_ctx_t *ctx = conn->proto_ctx;
    if (!ctx) return -1;
    uint32_t want_client = 0, want_backend = 0;
    if (!ctx->client_eof && buf_space(&ctx->c2b) > 0) want_client |= EPOLLIN;
    if (conn->state == CONN_STATE_CONNECTED && buf_len(&ctx->b2c) > 0) want_client |= EPOLLOUT;
    if (conn->state == CONN_STATE_CONNECTING) {
        want_backend = EPOLLOUT;
    } else if (conn->state == CONN_STATE_CONNECTED) {
        if (!ctx->backend_eof && buf_space(&ctx->b2c) > 0) want_backend |= EPOLLIN;
        if (buf_len(&ctx->c2b) > 0) want_backend |= EPOLLOUT;
    }

        if(conn->client_fd >= 0 && want_client != ctx->client_events) {
            if(event_loop_mod(conn->loop, conn->client_fd, want_client, &conn->client_handler) == -1){
                return -1;
            }
            ctx->client_events = want_client;
        }
        if(conn->backend_fd >= 0 && want_backend != ctx->backend_events) {
            if(event_loop_mod(conn->loop, conn->backend_fd, want_backend, &conn->backend_handler) == -1) {
                return -1;
            }
            ctx->backend_events = want_backend;
        }
    return 0;
}

static int l4_read_into_buf(int fd, buffer_t *buf, int *eof) {
    size_t avail = buf_writable_contig(buf);
    if(avail == 0) {
        return 0;
    }
    ssize_t n = recv(fd, buf_write_ptr(buf), avail, 0);

    if(n > 0) {
        buf_commit_write(buf, n);
    }
    else if(n == 0) {
        *eof = 1;
        return 0;
    }else {
        if(errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return 0;
        }
        perror("recv");
        return -1;
    }
    return 0;
}

static int l4_flush_buf(int fd, buffer_t *buf) {
    while (buf_readable_contig(buf) > 0) {
        size_t chunk = buf_readable_contig(buf);
        ssize_t n = send(fd, buf_read_ptr(buf), chunk, MSG_NOSIGNAL);

        if(n > 0) {
            buf_commit_read(buf, n);
        }else if(n == -1) {
            if(errno == EAGAIN || errno == EWOULDBLOCK) {
                return 0;
            }
            if(errno == EINTR) {
                continue;
            }
            perror("send");
            return -1;
        }
    }
    return 0;
}

static void l4_on_client(connection_t *conn, uint32_t events) {
    l4_conn_ctx_t *ctx = conn->proto_ctx;
    if(!ctx) {
        return;
    }

    if((events & EPOLLERR) || ((events & EPOLLHUP) && !(events & EPOLLIN))) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }
    if(events & EPOLLIN) {
        if(l4_read_into_buf(conn->client_fd, &ctx->c2b, &ctx->client_eof) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if(conn->state == CONN_STATE_CONNECTED && buf_len(&ctx->c2b) > 0) {
            if(l4_flush_buf(conn->backend_fd, &ctx->c2b) == -1) {
                conn_manager_close_connection(conn->mgr, conn);
                return;
            }
        }
    }
    if(events & EPOLLOUT && conn->state == CONN_STATE_CONNECTED) {
        if(l4_flush_buf(conn->client_fd, &ctx->b2c) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
    }
    
    if (l4_check_half_close(conn)) return;
    
    if(l4_update_events(conn) == -1) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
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

        if (l4_check_half_close(conn)) return;

        if(l4_update_events(conn) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        printf("connection %llu connnected to backend\n", (unsigned long long)conn->id);
        return;
    }
    else if(conn->state == CONN_STATE_CONNECTED) {
        if ((events & EPOLLERR) || ((events & EPOLLHUP) && !(events & EPOLLIN))) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if (events & EPOLLIN) {
            if (l4_read_into_buf(conn->backend_fd, &ctx->b2c, &ctx->backend_eof) == -1) {
                conn_manager_close_connection(conn->mgr, conn);
                return;
            }
            if (buf_len(&ctx->b2c) > 0 && l4_flush_buf(conn->client_fd, &ctx->b2c) == -1) {
                conn_manager_close_connection(conn->mgr, conn);
                return;
            }
        }
        if ((events & EPOLLOUT) && l4_flush_buf(conn->backend_fd, &ctx->c2b) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }

        if (l4_check_half_close(conn)) return;
        
        if (l4_update_events(conn) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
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
    
    if(inet_pton(AF_INET, backend_ip, &backend_addr.sin_addr) != 1) {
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