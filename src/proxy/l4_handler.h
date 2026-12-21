#ifndef L4_HANDLER_H
#define L4_HANDLER_H

#include "common/buffer.h"
#include "core/connection.h"
#include "core/event_loop.h"
#include <stdint.h>

typedef struct l4_conn_ctx l4_conn_ctx_t;

struct l4_conn_ctx {
    buffer_t c2b; // client to backend buffer
    buffer_t b2c; // backend to client buffer

    int client_eof;
    int backend_eof;

    int client_shut_wr;
    int backend_shut_wr;

    uint32_t client_events;
    uint32_t backend_events;
};

const conn_protocol_ops_t *l4_handle_ops(void);

int l4_handler_start(connection_t *conn, const char *backend_ip, uint16_t backend_port);

#endif