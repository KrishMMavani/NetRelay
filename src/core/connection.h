#ifndef CONNECTION_H
#define CONNECTION_H

#include "core/listener.h"

typedef enum {
    CONN_STATE_NEW,
    CONN_STATE_CONNECTING,
    CONN_STATE_CONNECTED,
    CONN_STATE_CLOSING
}conn_state_t;

// there is 4 states of connection which is enlisted here

typedef void (*client_cb)();
typedef void (*server_cb)();

typedef struct conn_protocol_ops{
    client_cb client;
    server_cb server;
    int close;
}conn_protocol_ops_t;

typedef struct connection{
    uint64_t id; // unique id
    conn_state_t state;
    proxy_mode_t mode;
    int client_fd;                  // client fd
    int backend_fd;                 // corresponding backend_fd
    struct sockaddr_in client_addr;    // client IP Port
    struct sockaddr_in backend_addr;    // server IP Port
    event_handler_t client_handler;  
    event_handler_t backend_handler; 

    connection_t *next; // intrusive LL next ptr
    connection_t *prev; // intrusive LL prev ptr

    event_loop_t *loop;
    conn_manager_t *mgr;
    const conn_protocol_ops_t *ops;
    void *proto_ctx;
}connection_t;

typedef struct conn_manager{
    event_loop_t *loop;
    connection_t *active_head;
    size_t active_count;
    uint64_t next_conn_id;
}conn_manager_t;

connection_t connection_create(event_loop_t *loop);
void conn_manager_destroy(conn_manager_t *mgr); 
connection_t *conn_manager_new_connection(conn_manager_t *mgr, int client_fd, const struct sockaddr_in *client_addr, proxy_mode_t mode, const conn_protocol_ops_t *ops);
int conn_attach_backend(connection_t *conn, int backend_fd, const struct sockaddr_in *backend_addr, uint32_t events);
void conn_manager_close_connection(conn_manager_t *mgr, connection_t *conn);

#endif