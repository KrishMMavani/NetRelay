#define _GNU_SOURCE

#include "proxy/l7_handler.h"

#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <string.h>

static void l7_on_close(connection_t *conn) {
    if(!conn) {
        return;
    }
    free(conn->proto_ctx);
    conn->proto_ctx = NULL;
}

static void l7_detach_backend(connection_t *conn) {
    if(!conn) {
        return;
    }
    l7_conn_ctx_t *ctx = conn->proto_ctx;

    if(conn->backend_fd >= 0) {
        event_loop_del(conn->loop, conn->backend_fd);
        close(conn->backend_fd);
        conn->backend_fd = -1;
        conn->backend_handler.fd = -1;
    }
    if(ctx) {
        ctx->backend_events = 0;
        ctx->backend_eof = 0;
    }
}

static int l7_connect_backend(connection_t *conn) {
    if(!conn || !conn->proto_ctx) {
        return -1;
    }
    l7_conn_ctx_t *ctx = conn->proto_ctx;
    backend_t *b = lb_select_backend(ctx->lb);
    if(!b) {
        return -1;
    }
    struct sockaddr_in backend_addr = {0};
    backend_addr.sin_family = AF_INET;
    backend_addr.sin_port = htons(b->port);
    if(inet_pton(AF_INET, b->ip, &backend_addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid backend IP: %s\n", b->ip);
        return -1;
    }
    int backend_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if(backend_fd == -1) {
        perror("socket");
        return -1;
    }
    int rc = connect(backend_fd, (struct sockaddr *)&backend_addr, sizeof(backend_addr));
    if(rc == 0) {
        if(conn_attach_backend(conn, backend_fd, &backend_addr, EPOLLOUT) == -1) {
            close(backend_fd);
            return -1;
        }
        conn->state = CONN_STATE_CONNECTED;
        ctx->state = L7_STATE_SEND_REQ;
        ctx->backend_events = EPOLLOUT;
    } else if(rc == -1 && errno == EINPROGRESS) {
        if(conn_attach_backend(conn, backend_fd, &backend_addr, EPOLLOUT) == -1) {
            close(backend_fd);
            return -1;
        }
        conn->state = CONN_STATE_CONNECTING;
        ctx->state = L7_STATE_CONNECTING_BACKEND;
        ctx->backend_events = EPOLLOUT;
    } else {
        perror("connect");
        close(backend_fd);
        return -1;
    }
    printf("L7 routing conn #%llu %s %s -> %s:%u\n",
           (unsigned long long)conn->id, ctx->req.method, ctx->req.target, b->ip, b->port);
    return 0;
}

static int l7_read_into_buf(int fd, buffer_t *buf, int *eof) {
    size_t avail = buf_writable_contig(buf);
    if(avail == 0) {
        return 0;
    }
    ssize_t n = recv(fd, buf_write_ptr(buf), avail, 0);

    if(n > 0) {
        buf_commit_write(buf, n);
    } else if(n == 0) {
        *eof = 1;
        return 0;
    } else {
        if(errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return 0;
        }
        perror("recv");
        return -1;
    }
    return 0;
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
            if(!ctx->backend_eof && !ctx->res_done && buf_space(&ctx->b2c) > 0) {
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


static int l7_flush_buf(int fd, buffer_t *buf) {
    while(buf_readable_contig(buf) > 0) {
        size_t chunk = buf_readable_contig(buf);
        ssize_t n = send(fd, buf_read_ptr(buf), chunk, MSG_NOSIGNAL);

        if(n > 0) {
            buf_commit_read(buf, n);
        } else if(n == -1) {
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

static int l7_flush_req(int fd, buffer_t *buf, size_t *remaining) {
    while (*remaining > 0 && buf_readable_contig(buf) > 0) {
        size_t chunk = buf_readable_contig(buf);
        if (chunk > *remaining) {
            chunk = *remaining;
        }
        ssize_t n = send(fd, buf_read_ptr(buf), chunk, MSG_NOSIGNAL);
        if (n > 0) {
            buf_commit_read(buf, (size_t)n);
            *remaining -= (size_t)n;
        } else if (n == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return 0;
            if (errno == EINTR) continue;
            perror("send");
            return -1;
        }
    }
    return 0;
}

static void l7_finish_response(connection_t *conn) {
    l7_detach_backend(conn);
    l7_conn_ctx_t *ctx = conn->proto_ctx;
    http_response_init(&ctx->res);
    if(ctx->req.keep_alive && !ctx->client_eof) {
        conn->state = CONN_STATE_NEW;
        ctx->res_header_parsed = 0;
        ctx->res_bytes_remaining = 0;
        ctx->res_done = 0;
        ctx->state = L7_STATE_READ_REQ;
        http_request_init(&ctx->req);
        if(l7_update_events(conn) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
        }
    }else {
        conn_manager_close_connection(conn->mgr, conn);
    }
}

static void l7_on_client(connection_t *conn, uint32_t events) {
    l7_conn_ctx_t *ctx = conn->proto_ctx;
    if(!ctx) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }

    if((events & EPOLLERR) || ((events & EPOLLHUP) && !(events & EPOLLIN))) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }

    if(ctx->state == L7_STATE_READ_REQ && (events & EPOLLIN)) {
        if(l7_read_into_buf(conn->client_fd, &ctx->c2b, &ctx->client_eof) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if(buf_len(&ctx->c2b) > 0) {
            uint8_t tmp[BUFFER_SIZE];
            size_t n = buf_peek(&ctx->c2b, tmp, BUFFER_SIZE);
            if(n > 0) {
                size_t consumed = 0;
                http_parser_result_t res = http_parse_request(&ctx->req, (const char *)tmp, n, &consumed);
                    if(res == HTTP_PARSE_OK) {
                        ctx->req_to_send = consumed;
                        if(l7_connect_backend(conn) == -1) {
                            conn_manager_close_connection(conn->mgr, conn);
                            return;
                        }
                    } else if(res == HTTP_PARSE_ERROR) {
                        conn_manager_close_connection(conn->mgr, conn);
                        return;
                    } else if(res == HTTP_PARSE_NEED_MORE) {
                        if(ctx->client_eof || buf_space(&ctx->c2b) == 0) {
                            conn_manager_close_connection(conn->mgr, conn);
                            return;
                        }
                    }
            }
        } else  if(ctx->client_eof){
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
    }else if(ctx->state == L7_STATE_RELAY_RES && (events & EPOLLOUT)) {
        if(l7_flush_buf(conn->client_fd, &ctx->b2c) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if((ctx->res_done || ctx->backend_eof) && buf_len(&ctx->b2c) == 0) {
            l7_finish_response(conn);
            return;
        }
    }
    if(l7_update_events(conn) == -1) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }
}

static void l7_on_backend(connection_t *conn, uint32_t events) {
    l7_conn_ctx_t *ctx = conn->proto_ctx;
    if(!ctx) {
        return;
    }
    if(ctx->state == L7_STATE_CONNECTING_BACKEND) {
        int err = 0;
        socklen_t len = sizeof(err);
        if(getsockopt(conn->backend_fd, SOL_SOCKET, SO_ERROR, &err, &len) == -1) {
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

        ctx->state = L7_STATE_SEND_REQ;

        if(l7_flush_req(conn->backend_fd, &ctx->c2b, &ctx->req_to_send) == -1) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }

        if(ctx->req_to_send == 0) {
            ctx->state = L7_STATE_RELAY_RES;
        }
    } else if(ctx->state == L7_STATE_RELAY_RES) {
        if(events & EPOLLERR) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if((events & EPOLLHUP) && !(events & EPOLLIN)) {
            ctx->backend_eof = 1;
        }
        if(events & EPOLLIN) {
            size_t before = buf_len(&ctx->b2c);
            if(l7_read_into_buf(conn->backend_fd, &ctx->b2c, &ctx->backend_eof) == -1) {
                conn_manager_close_connection(conn->mgr, conn);
                return;
            }
            size_t got = buf_len(&ctx->b2c) - before;
            
            if(!ctx->res_header_parsed && buf_len(&ctx->b2c) > 0) {
                uint8_t tmp[BUFFER_SIZE];
                size_t n = buf_peek(&ctx->b2c, tmp, BUFFER_SIZE);
                if(n > 0) {
                    http_parser_result_t res = http_parse_response_headers(&ctx->res, (const char *)tmp, n, strcmp(ctx->req.method, "HEAD") == 0);
                    if(res == HTTP_PARSE_ERROR) {
                        conn_manager_close_connection(conn->mgr, conn);
                        return;
                    } else if(res == HTTP_PARSE_NEED_MORE) {
                        if(ctx->backend_eof || buf_space(&ctx->b2c) == 0) {
                            conn_manager_close_connection(conn->mgr, conn);
                            return;
                        }
                    } else if(res == HTTP_PARSE_OK) {
                        ctx->res_header_parsed = 1;
                        if(!ctx->res.close_delimited) {
                            size_t total = ctx->res.header_length + ctx->res.content_length;
                            if(n >= total) {
                                ctx->res_bytes_remaining = 0;
                                ctx->res_done = 1;
                            } else {
                                ctx->res_bytes_remaining = total - n;
                            }
                        }
                    }
                }
            } else if(ctx->res_header_parsed && !ctx->res.close_delimited && !ctx->res_done) {
                if(got >= ctx->res_bytes_remaining) {
                    ctx->res_bytes_remaining = 0;
                    ctx->res_done = 1;
                } else {
                    ctx->res_bytes_remaining -= got;
                }
            }

            if(ctx->res_header_parsed && buf_len(&ctx->b2c) > 0) {
                if(l7_flush_buf(conn->client_fd, &ctx->b2c) == -1) {
                    conn_manager_close_connection(conn->mgr, conn);
                    return;
                }
            }
        }
        if((ctx->res_done || ctx->backend_eof) && buf_len(&ctx->b2c) == 0) {
            l7_finish_response(conn);
            return;
        }
    } else if(ctx->state == L7_STATE_SEND_REQ) {
        if(events & (EPOLLHUP | EPOLLERR)) {
            conn_manager_close_connection(conn->mgr, conn);
            return;
        }
        if(events & EPOLLOUT) {
            if(l7_flush_req(conn->backend_fd, &ctx->c2b, &ctx->req_to_send) == -1) {
                conn_manager_close_connection(conn->mgr, conn);
                return;
            }
            if(ctx->req_to_send == 0) {
                ctx->state = L7_STATE_RELAY_RES;
            }
        }
    }
    if(l7_update_events(conn) == -1) {
        conn_manager_close_connection(conn->mgr, conn);
        return;
    }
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
    http_response_init(&ctx->res);
    ctx->state = L7_STATE_READ_REQ;
    ctx->client_events = EPOLLIN;
    ctx->backend_events = 0;
    ctx->lb = lb;
    conn->proto_ctx = ctx;
    return 0;
}

const conn_protocol_ops_t *l7_handle_ops(void) {
    static conn_protocol_ops_t g_l7_ops;
    g_l7_ops.on_backend = l7_on_backend;
    g_l7_ops.on_client = l7_on_client;
    g_l7_ops.on_close = l7_on_close;

    return &g_l7_ops;
}