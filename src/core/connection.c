#include "core/connection.h"
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

static void conn_manager_flush_closed(void *user_data) {
    conn_manager_t *mgr = user_data;
    if(!mgr) {
        return;
    }
    while(mgr->closing_head != NULL) {
        connection_t *conn = mgr->closing_head;
        mgr->closing_head = conn->next;
        free(conn);
    }
}

conn_manager_t *conn_manager_create(event_loop_t *loop) {
    if(!loop){
        return NULL;
    }
    conn_manager_t *mgr;
    mgr = calloc(1, sizeof(*mgr));
    if(mgr == NULL) {
        fprintf(stderr, "Memory Allocation Problem\n");
        return NULL;
    }
    mgr->active_count = 0;
    mgr->active_head = NULL;
    mgr->loop = loop;
    mgr->next_conn_id = 1;
    event_loop_set_post_cb(loop, conn_manager_flush_closed, mgr);
    return mgr;
}


// private helper function to insert conn at front of LL
static void list_add_active(conn_manager_t *mgr, connection_t *conn) {
    conn->prev = NULL;
    conn->next = mgr->active_head;
    if(mgr->active_head)
        mgr->active_head->prev = conn;
    mgr->active_head = conn;
    mgr->active_count++;
}

// private helper function to remove conn from LL
static void list_remove_active(conn_manager_t *mgr, connection_t *conn) {
    if(conn->prev != NULL){
        conn->prev->next = conn->next;
    } else {
        mgr->active_head = conn->next;
    }
    if(conn->next != NULL) {
        conn->next->prev = conn->prev;
    }
    conn->prev = NULL;
    conn->next = NULL;
    mgr->active_count--;
}
  
static void conn_client_event_cb(event_handler_t *handler, uint32_t events) {
    connection_t * conn = handler->data;
    if(!conn || conn->state == CONN_STATE_CLOSING)
        return;
    if(conn->ops && conn->ops->on_client) {
        conn->ops->on_client(conn, events);
    }
}

static void conn_backend_event_cb(event_handler_t *handler, uint32_t events) {
    connection_t * conn = handler->data;
    if(!conn || conn->state == CONN_STATE_CLOSING)
        return;
    if(conn->ops && conn->ops->on_backend) {
        conn->ops->on_backend(conn, events);
    }
}


connection_t *conn_manager_new_connection(conn_manager_t *mgr, int client_fd, const struct sockaddr_in *client_addr, proxy_mode_t mode, const conn_protocol_ops_t *ops) {
    if(!mgr || client_fd < 0 || !ops)
        return NULL;
    connection_t* conn;
    conn = calloc(1, sizeof(*conn));
    if(conn == NULL) {
        fprintf(stderr, "Memory Allocation Problem\n");
        return NULL;
    }
    conn->id = mgr->next_conn_id++;
    conn->state = CONN_STATE_NEW;
    conn->mode = mode;
    conn->client_fd = client_fd;
    conn->backend_fd = -1; // (calloc automatically assigns this as 0, which is STDIN_FILENO)
    if(client_addr != NULL) {
        conn->client_addr = *client_addr;
    }
    conn->loop = mgr->loop;
    conn->mgr = mgr;
    conn->ops = ops;

    conn->client_handler.fd = client_fd;
    conn->client_handler.cb = conn_client_event_cb;
    conn->client_handler.data = conn;

    conn->backend_handler.fd = -1;

    if(event_loop_add(mgr->loop, client_fd, EPOLLIN, &conn->client_handler) == -1)   {
        free(conn);
        return NULL;
    }

    list_add_active(mgr, conn);

    return conn;
}

int conn_attach_backend(connection_t* conn, int backend_fd, const struct sockaddr_in *backend_addr, uint32_t events) {
    if(!conn || backend_fd < 0 || conn->state == CONN_STATE_CLOSING) {
        return -1;
    }
    if(conn->backend_fd >= 0) {
        return -1; // already attached backend_fd
    }

    conn->backend_fd = backend_fd;
    if(backend_addr)
        conn->backend_addr = *backend_addr;
    conn->backend_handler.fd = backend_fd;
    conn->backend_handler.cb = conn_backend_event_cb;
    conn->backend_handler.data = conn;

    if(event_loop_add(conn->loop, backend_fd, events, &conn->backend_handler) == -1) {
        conn->backend_fd = -1;
        conn->backend_handler.fd = -1;
        return -1;
    }
    return 0;
}

void conn_manager_close_connection(conn_manager_t *mgr, connection_t *conn){
    if(!mgr || !conn || conn->state == CONN_STATE_CLOSING)
        return;
    
    conn->state = CONN_STATE_CLOSING;
    if(conn->client_fd >=0) {
        event_loop_del(conn->loop, conn->client_fd);
        close(conn->client_fd);
        conn->client_fd = -1;
    }
    if(conn->backend_fd >= 0){
        event_loop_del(conn->loop, conn->backend_fd);
        close(conn->backend_fd);
        conn->backend_fd = -1;
    }
    if(conn->ops && conn->ops->on_close) {
        conn->ops->on_close(conn);
    }
    list_remove_active(mgr, conn);

    conn->next = mgr->closing_head;
    mgr->closing_head = conn;
}

void conn_manager_destroy(conn_manager_t *mgr) {
    if(!mgr)
        return;
    connection_t *cur = mgr->active_head;
    while (cur != NULL) {
        connection_t *next = cur->next; /* MUST save next before close frees cur! */
        conn_manager_close_connection(mgr, cur);
        cur = next;
    }

    conn_manager_flush_closed(mgr);

    event_loop_set_post_cb(mgr->loop, NULL, NULL);

    free(mgr);
}