
#define _POSIX_C_SOURCE 200809L
// This tells compatible system headers to expose interfaces associated with POSIX.1-2008, where applicable.

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define LISTEN_PORT 8080
#define BACKEND_PORT 9001
#define BUFFER_SIZE 4096

// this function creates the listening socket for xlb
static int create_listener(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0); // creates the socket
    if (fd == -1) {
        perror("socket");
        return -1;
    }
    int opt = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) == -1) {
        perror("setsockopt");
        close(fd);
        return -1;
    }

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(port),
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) { // assigns its local address
        perror("bind");
        close(fd);
        return -1;
    }

    if (listen(fd, 128) == -1) { // makes it a listening socket
        perror("listen");
        close(fd);
        return -1;
    }

    return fd;
}

// This creates the second TCP connection, from xlb to the backend.
static int connect_backend(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("backend socket");
        return -1;
    }

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(BACKEND_PORT)
    };

    if (inet_pton(AF_INET, "127.0.0.1",
                  &addr.sin_addr) != 1) {
        fprintf(stderr, "Invalid backend address\n");
        close(fd);
        return -1;
    }

    if (connect(fd, (struct sockaddr *)&addr,
                sizeof(addr)) == -1) {
        perror("connect backend");
        close(fd);
        return -1;
    }

    return fd;
}

/* This initial version uses blocking sockets. */
static int send_all(int fd, const char *buf, size_t len)
{
    size_t sent = 0;

    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent,
                         MSG_NOSIGNAL);

        if (n > 0) {
            sent += (size_t)n;
        } else if (n == -1 && errno == EINTR) {
            continue;
        } else {
            if (n == 0)
                errno = EPIPE;

            perror("send");
            return -1;
        }
    }

    return 0;
}
// either side can send data at any time, so management of this is done by this function
static void relay(int client_fd, int backend_fd)
{
    struct pollfd fds[2] = {
        { .fd = client_fd,  .events = POLLIN }, // POLLIN = Notify us when data can be read
        { .fd = backend_fd, .events = POLLIN }
    };

    int client_read_open = 1;
    int backend_read_open = 1;

    while (client_read_open || backend_read_open) {
        int rc = poll(fds, 2, -1);

        if (rc == -1) {
            if (errno == EINTR)
                continue;

            perror("poll");
            break;
        }

        for (int i = 0; i < 2; i++) {
            int *read_open = (i == 0)
                ? &client_read_open : &backend_read_open;

            if (!*read_open)
                continue;

            if (!(fds[i].revents &
                  (POLLIN | POLLHUP | POLLERR | POLLNVAL)))
                continue;

            if (fds[i].revents & POLLNVAL) {
                *read_open = 0;
                shutdown(fds[1 - i].fd, SHUT_WR);
                continue;
            }

            char buf[BUFFER_SIZE];
            ssize_t n = recv(fds[i].fd, buf, sizeof(buf), 0);

            if (n > 0) {
                if (send_all(fds[1 - i].fd, buf,
                             (size_t)n) == -1) {
                    client_read_open = 0;
                    backend_read_open = 0;
                    break;
                }
            } else if (n == 0) {
                *read_open = 0;
                shutdown(fds[1 - i].fd, SHUT_WR);
            } else if (errno != EINTR && errno != EAGAIN && // if n == -1 case
                       errno != EWOULDBLOCK) {
                perror("recv");
                client_read_open = 0;
                backend_read_open = 0;
                break;
            }
        }

        fds[0].events = client_read_open ? POLLIN : 0;
        fds[1].events = backend_read_open ? POLLIN : 0;
    }
}

int main(void)
{
    int listener = create_listener(LISTEN_PORT);
    if (listener == -1)
        return EXIT_FAILURE;

    printf("xlb listening on port %d\n", LISTEN_PORT);

    for (;;) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);

        int client_fd = accept(listener,
                               (struct sockaddr *)&client_addr,
                               &addr_len); 
                               // accepts an incoming connection

        if (client_fd == -1) {
            if (errno == EINTR)
                continue;

            perror("accept");
            continue;
        }

        printf("Client connected\n");

        int backend_fd = connect_backend();

        if (backend_fd == -1) {
            close(client_fd);
            continue;
        }

        relay(client_fd, backend_fd);

        close(client_fd);
        close(backend_fd);

        printf("Client disconnected\n");
    }

    close(listener);
    return EXIT_SUCCESS;
}
