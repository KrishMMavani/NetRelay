#ifndef HTTP_PARSER_H
#define HTTP_PARSER_H

#define HTTP_MAX_METHOD_LEN 16
#define HTTP_MAX_TARGET_LEN 2048
#define HTTP_MAX_HEADER_SIZE 8192

#include <stddef.h>

typedef struct http_request http_request_t;
typedef struct http_response http_response_t;

typedef enum {
    HTTP_PARSE_OK, 
    HTTP_PARSE_NEED_MORE,
    HTTP_PARSE_ERROR
}http_parser_result_t;

struct http_request {
    int version_minor;
    char method[HTTP_MAX_METHOD_LEN];
    char target[HTTP_MAX_TARGET_LEN];
    size_t content_length;
    size_t header_length;
    size_t total_length;
    int has_content_length;
    int has_host;
    int keep_alive;
};

struct http_response {
    int version_minor;
    int status_code;
    size_t content_length;
    size_t header_length;
    int has_content_length;
    int keep_alive;
    int close_delimited;
};

void http_request_init(http_request_t *req);

http_parser_result_t http_parse_request(http_request_t *req, const char *data, size_t len, size_t *consumed);

void http_response_init(http_response_t *res);

http_parser_result_t http_parse_response_headers(http_response_t *res, const char *data,
                                                 size_t len, int is_head_req);

#endif