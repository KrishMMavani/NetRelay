#ifndef BUFFER_H
#define BUFFER_H
#include <stdint.h>
#include <stddef.h>

#define BUFFER_SIZE 16384

typedef struct buffer buffer_t;

struct buffer {
    uint8_t data[BUFFER_SIZE];
    size_t tail;
    size_t head;
    size_t len;
};

void buf_init(buffer_t *buff);
size_t buf_readable_contig(const buffer_t *buff);
size_t buf_writable_contig(const buffer_t *buff);
const uint8_t *buf_read_ptr(const buffer_t* buff);
uint8_t *buf_write_ptr(buffer_t* buff);
void buf_commit_read(buffer_t *buff, size_t n);
void buf_commit_write(buffer_t *buff, size_t n);
size_t buf_len(const buffer_t* buff);
size_t buf_space(const buffer_t* buff);
size_t buf_peek(const buffer_t *buff, uint8_t *dst, size_t max_len);

#endif