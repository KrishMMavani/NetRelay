#include "proxy/l7_handler.h"

#include <stdlib.h>
#include <stdio.h>

static void l7_on_close(connection_t *conn) {
    if(!conn) {
        return;
    }
    free(conn->proto_ctx);
    conn->proto_ctx = NULL;
}

static int l7_update_events(connection_t *conn) {
    if(!conn) {
        return -1;
    }
    l7_conn_ctx_t *ctx = conn->proto_ctx;
    if(!ctx) {
        return -1;
    }

    uint32_t want_client = 0, want_backend = 0;

    switch(ctx->state) {
        case L7_STATE_READ_REQ:
            if(!ctx->client_eof && buf_space(&ctx->c2b) > 0) {
                want_client |= EPOLLIN;
            }
            break;
        
        case L7_STATE_CONNECTING_BACKEND:
            want_backend |= EPOLLOUT;
            break;
        
        case L7_STATE_SEND_REQ:
            if(ctx->req_to_send > 0) {
                want_backend |= EPOLLOUT;
            }
            break;

        case L7_STATE_RELAY_RES:
            if(buf_len(&ctx->b2c) > 0) {
                want_client |= EPOLLOUT;
            }
            if(!ctx->backend_eof && buf_space(&ctx->b2c) > 0) {
                want_backend |= EPOLLIN;
            }
            break;
    }
    if(conn->client_fd >= 0 && want_client != ctx->client_events) {
        if(event_loop_mod(conn->loop, conn->client_fd, want_client, &conn->client_handler) == -1) {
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

int l7_handler_start(connection_t *conn, load_balancer_t *lb) {
    if(!conn || !lb || conn->state == CONN_STATE_CLOSING || conn->proto_ctx != NULL) {
        return -1;
    }
    l7_conn_ctx_t *ctx;
    ctx = calloc(1, sizeof(*ctx));
    if(!ctx) {
        return -1;
    }
    buf_init(&ctx->c2b);
    buf_init(&ctx->b2c);

    http_request_init(&ctx->req);
    ctx->state = L7_STATE_READ_REQ;
    ctx->client_events = EPOLLIN;
    ctx->backend_events = 0;
    ctx->lb = lb;
    conn->proto_ctx = ctx;
    return 0;
}