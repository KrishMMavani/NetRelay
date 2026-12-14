#include <stdio.h>
#include "core/event_loop.h"

int main(){
    printf("NetRelay Starting\n");
    event_loop_t *loop = event_loop_create();
    event_loop_destroy(loop);
    return 0;
}