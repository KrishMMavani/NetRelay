#include "common/buffer.h"
#include <string.h>
void buf_init(buffer_t *buff) {
    if(!buff){
        return;
    }
    buff->tail = 0;
    buff->head = 0;
    buff->len = 0;
}

size_t buf_len(const buffer_t* buff) {
    if(!buff) {
        return 0;
    }
    return buff->len;
}

size_t buf_space(const buffer_t *buff) {
    if(!buff) {
        return 0;
    }
    return (BUFFER_SIZE - buff->len);
}

size_t buf_readable_contig(const buffer_t *buff) {
    if(!buff || buff->len == 0) {
        return 0;
    }
    if(buff->head < buff->tail) {
        return buff->tail-buff->head; 
    }else {
        return BUFFER_SIZE - buff->head;
    }
}

size_t buf_writable_contig(const buffer_t *buff) {
    if(!buff || buff->len == BUFFER_SIZE) {
        return 0;
    }
    if(buff->tail < buff->head) {
        return (buff->head - buff->tail);
    }else {
        return BUFFER_SIZE - buff->tail;
    }
}

const uint8_t *buf_read_ptr(const buffer_t *buff) {
    if(!buff) {
        return NULL;
    }
    return (buff->data + buff->head);
}

uint8_t *buf_write_ptr(buffer_t *buff) {
    if(!buff) {
        return NULL;
    }
    return (buff->data + buff->tail);
}

void buf_commit_write(buffer_t *buff, size_t n) {
    if(!buff || n == 0) {
        return;
    }
    size_t available = BUFFER_SIZE - buff->len;
    if(n > available) {
        n = available;
    }
    buff->tail = (buff->tail + n) % BUFFER_SIZE;
    buff->len += n;
}

void buf_commit_read(buffer_t *buff, size_t n) {
    if(!buff || n == 0) {
        return;
    }
    if(n > buff->len) {
        n = buff->len;
    }
    buff->head = (buff->head + n) % BUFFER_SIZE;
    buff->len -= n;
}

size_t buf_peek(const buffer_t *buff, uint8_t *dst, size_t max_len) {
    if(!buff || !dst || max_len == 0) {
        return 0;
    }
    size_t to_copy = 0;
    if(buff->len < max_len) {
        to_copy = buff->len;
    }else {
        to_copy = max_len;
    }
    size_t first = buf_readable_contig(buff);
    if(first > to_copy) {
        first = to_copy;
    }
    memcpy(dst, buff->data + buff->head, first);

    if(first < to_copy) {
        size_t second = to_copy - first;
        memcpy(dst + first, buff->data, second);
    }
    if(to_copy == 0) {
        return 0;
    }
    return to_copy;
}