#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../common/log.h"
#include "../common/net_utils.h"
#include "../core/event_loop.h"
#include "../core/listener.h"

static event_loop_t *g_loop = NULL;

static void handle_signal(int sig)
{
    (void)sig;
    LOG_INFO("Shutdown signal received, stopping event loop...");
    if (g_loop) {
        event_loop_stop(g_loop);
    }
}

static void on_client_accepted(int client_fd,
                               const struct sockaddr_in *client_addr,
                               proxy_mode_t mode,
                               void *user_data)
{
    (void)user_data;

    char addr_str[64];
    net_format_ip_port(client_addr, addr_str, sizeof(addr_str));

    LOG_INFO("New connection accepted: %s (mode: %s, fd: %d)",
             addr_str,
             mode == PROXY_MODE_L4_TCP ? "L4_TCP" : "L7_HTTP",
             client_fd);

    /* For Milestone 1 verification: Send a banner and close socket */
    const char *banner = "HTTP/1.1 200 OK\r\n"
                         "Content-Length: 53\r\n"
                         "Connection: close\r\n\r\n"
                         "NetRelay Core I/O Engine and Non-Blocking epoll OK!\n";

    ssize_t sent = send(client_fd, banner, strlen(banner), MSG_NOSIGNAL);
    (void)sent;

    close(client_fd);
    LOG_INFO("Client %s handled and closed (Milestone 1 check)", addr_str);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    uint16_t listen_port = 8080;
    const char *bind_ip = "0.0.0.0";

    /* Set up signal handlers for graceful shutdown */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    /* Ignore SIGPIPE so writing to closed sockets returns EPIPE instead of terminating */
    signal(SIGPIPE, SIG_IGN);

    LOG_INFO("Starting NetRelay - Milestone 1 (Core I/O & Non-Blocking epoll)");

    g_loop = event_loop_create(1024);
    if (!g_loop) {
        LOG_ERROR("Failed to create event loop");
        return EXIT_FAILURE;
    }

    listener_t *listener = listener_create(bind_ip, listen_port,
                                           PROXY_MODE_L4_TCP,
                                           on_client_accepted,
                                           NULL);
    if (!listener) {
        LOG_ERROR("Failed to create listener on port %u", listen_port);
        event_loop_destroy(g_loop);
        return EXIT_FAILURE;
    }

    if (listener_start(listener, g_loop) == -1) {
        LOG_ERROR("Failed to start listener in event loop");
        listener_destroy(listener);
        event_loop_destroy(g_loop);
        return EXIT_FAILURE;
    }

    LOG_INFO("NetRelay running. Listening on %s:%u (Press Ctrl+C to stop)", bind_ip, listen_port);

    /* Run the single-threaded epoll event loop */
    int rc = event_loop_run(g_loop, -1);
    if (rc == -1) {
        LOG_ERROR("Event loop exited with error");
    }

    LOG_INFO("Cleaning up resources...");
    listener_destroy(listener);
    event_loop_destroy(g_loop);
    LOG_INFO("NetRelay shutdown complete");

    return rc == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
