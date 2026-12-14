#include <stdio.h>
#include "core/event_loop.h"
#include <unistd.h>
#include <string.h>
static void on_stdin_ready(event_handler_t *h, uint32_t events){
    if (events & EPOLLIN) {
        char buf[256];
        ssize_t n = read(h->fd, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            printf("Read %zd bytes: %s", n, buf);
            if (strncmp(buf, "quit", 4) == 0) event_loop_stop(h->data);
        } else { /* n == 0 (Ctrl+D EOF) or n == -1 (error) */
            if (n == -1) perror("read");
            event_loop_stop(h->data);
        }
    }
}

int main(void){
    printf("NetRelay Starting\n");
    event_loop_t *loop = event_loop_create();
    if(!loop)
        return -1;
    event_handler_t handler;
    handler.fd = STDIN_FILENO;
    handler.cb = on_stdin_ready;
    handler.data = loop;

    if(event_loop_add(loop, STDIN_FILENO, EPOLLIN, &handler) == -1)
        return -1;
    if(event_loop_run(loop, -1) == -1)
        return -1;
    event_loop_del(loop, STDIN_FILENO);
    event_loop_destroy(loop);
    return 0;
}