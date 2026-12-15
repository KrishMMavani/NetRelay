#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include "core/event_loop.h"
#include <unistd.h>
#include <string.h>
#include "core/listener.h"
#include <arpa/inet.h>
#include <signal.h>
#include <sys/socket.h>

// test function for event_loop needed to call at handle.cb = on_stdin_ready

// static void on_stdin_ready(event_handler_t *h, uint32_t events){
//     if (events & EPOLLIN) {
//         char buf[256];
//         ssize_t n = read(h->fd, buf, sizeof(buf) - 1);
//         if (n > 0) {
//             buf[n] = '\0';
//             printf("Read %zd bytes: %s", n, buf);
//             if (strncmp(buf, "quit", 4) == 0) event_loop_stop(h->data);
//         } else { /* n == 0 (Ctrl+D EOF) or n == -1 (error) */
//             if (n == -1) perror("read");
//             event_loop_stop(h->data);
//         }
//     }
// }

static void on_client_accept(int client_fd, const struct sockaddr_in *client_addr, proxy_mode_t mode, void *user_data) {
    (void) mode;
    (void) user_data;
    char ip_str[INET_ADDRSTRLEN];
    if(inet_ntop(AF_INET, &(client_addr->sin_addr), ip_str, INET_ADDRSTRLEN) == NULL) {
        perror("inet_ntop");
        close(client_fd);
        return;
    }
    uint16_t port = ntohs(client_addr->sin_port);

    printf("IP : %s, Port : %d\n", ip_str, port);

    const char *response =
        "HTTP/1.1 200 OK\r\n"
        "Content-Length: 12\r\n"
        "Connection: close\r\n"
        "\r\n"
        "NetRelay OK\n";    
    
    if(send(client_fd, response, strlen(response), MSG_NOSIGNAL) == -1){
        perror("send");
        close(client_fd);
        return;
    }
    close(client_fd);
}

static event_loop_t *g_loop = NULL;
static void handle_signal(int sig) {
    (void)sig;
    if (g_loop) {
        event_loop_stop(g_loop);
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
    listener_t *l = listener_create("0.0.0.0", 8080, PROXY_MODE_L4_TCP,
                                    on_client_accept, NULL);
    if (!l) {
        event_loop_destroy(g_loop);
        return 1;
    }
    if (listener_start(l, g_loop) == -1) {
        listener_destroy(l);
        event_loop_destroy(g_loop);
        return 1;
    }
    printf("Listening on 0.0.0.0:8080...\n");
    int rc = event_loop_run(g_loop, -1);
    listener_destroy(l);
    event_loop_destroy(g_loop);
    g_loop = NULL;
    return (rc == -1) ? 1 : 0;
}