#ifndef L7_HANDLER_H
#define L7_HANDLER_H

#include "common/buffer.h"
#include "core/connection.h"
#include "core/event_loop.h"
#include "lb/load_balancer.h"
#include "http/http_parser.h"
#include <stdint.h>

typedef struct l7_conn_ctx l7_conn_ctx_t;

typedef enum {
    L7_STATE_CONNECTING_BACKEND,
    L7_STATE_SEND_REQ,
    L7_STATE_RELAY_RES,
    L7_STATE_READ_REQ
}l7_state_t;

struct l7_conn_ctx {
    buffer_t c2b;
    buffer_t b2c;

    l7_state_t state;

    http_request_t req;
    http_response_t res;
    int res_header_parsed;
    size_t res_bytes_remaining;
    int res_done;
    size_t req_to_send;

    int client_eof;
    int backend_eof;

    uint32_t backend_events;
    uint32_t client_events;
    load_balancer_t *lb;
};

const conn_protocol_ops_t *l7_handle_ops(void);

int l7_handler_start(connection_t *conn, load_balancer_t *lb);

#endif