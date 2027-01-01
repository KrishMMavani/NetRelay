#include "http/http_parser.h"

#include <ctype.h>
#include <stdint.h>
#include <string.h>

void http_request_init(http_request_t *req) {
    if (!req) {
        return;
    }
    memset(req, 0, sizeof(*req));
}

static size_t find_header_end(const char *data, size_t len) {
    if (len < 4) {
        return 0;
    }
    for (size_t i = 0; i <= len - 4; i++) {
        if (data[i] == '\r' && data[i + 1] == '\n' &&
            data[i + 2] == '\r' && data[i + 3] == '\n') {
            return i + 4;
        }
    }
    return 0;
}

static int parse_request_line(http_request_t *req, const char *line, size_t line_len) {
    const char *line_end = line + line_len;

    const char *sp1 = memchr(line, ' ', line_len);
    if (!sp1 || sp1 == line) {
        return -1;
    }
    size_t method_len = (size_t)(sp1 - line);
    if (method_len >= HTTP_MAX_METHOD_LEN) {
        return -1;
    }

    const char *target_start = sp1 + 1;
    const char *sp2 = memchr(target_start, ' ', (size_t)(line_end - target_start));
    if (!sp2 || sp2 == target_start) {
        return -1;
    }
    size_t target_len = (size_t)(sp2 - target_start);
    if (target_len >= HTTP_MAX_TARGET_LEN) {
        return -1;
    }

    const char *ver_start = sp2 + 1;
    size_t ver_len = (size_t)(line_end - ver_start);
    if (ver_len != 8 || memcmp(ver_start, "HTTP/1.", 7) != 0) {
        return -1;
    }
    if (ver_start[7] != '0' && ver_start[7] != '1') {
        return -1;
    }

    memcpy(req->method, line, method_len);
    req->method[method_len] = '\0';
    memcpy(req->target, target_start, target_len);
    req->target[target_len] = '\0';
    req->version_minor = ver_start[7] - '0';
    req->keep_alive = (req->version_minor == 1) ? 1 : 0;
    return 0;
}

static int eq_ignore_case(const char *a, const char *b, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
            return 0;
        }
    }
    return 1;
}

static void trim_ows(const char **start, size_t *len) {
    while (*len > 0 && (**start == ' ' || **start == '\t')) {
        (*start)++;
        (*len)--;
    }
    while (*len > 0 && ((*start)[*len - 1] == ' ' || (*start)[*len - 1] == '\t')) {
        (*len)--;
    }
}

static int parse_content_length(const char *val, size_t len, size_t *out) {
    if (len == 0) {
        return -1;
    }
    size_t acc = 0;
    for (size_t i = 0; i < len; i++) {
        if (val[i] < '0' || val[i] > '9') {
            return -1;
        }
        size_t digit = (size_t)(val[i] - '0');
        if (acc > (SIZE_MAX - digit) / 10) {
            return -1;
        }
        acc = acc * 10 + digit;
    }
    *out = acc;
    return 0;
}

static void parse_connection_header(const char *val, size_t val_len, int *keep_alive) {
    const char *p = val;
    const char *end = val + val_len;
    while (p < end) {
        const char *comma = memchr(p, ',', (size_t)(end - p));
        const char *tok_end = comma ? comma : end;
        const char *tok = p;
        size_t tok_len = (size_t)(tok_end - p);
        trim_ows(&tok, &tok_len);
        if (tok_len == 5 && eq_ignore_case(tok, "close", 5)) {
            *keep_alive = 0;
        } else if (tok_len == 10 && eq_ignore_case(tok, "keep-alive", 10)) {
            *keep_alive = 1;
        }
        p = comma ? comma + 1 : end;
    }
}

static int parse_header_line(http_request_t *req, const char *line, size_t line_len) {
    const char *colon = memchr(line, ':', line_len);
    if (!colon || colon == line) {
        return -1;
    }
    size_t name_len = (size_t)(colon - line);
    const char *val = colon + 1;
    size_t val_len = line_len - name_len - 1;
    trim_ows(&val, &val_len);

    if (name_len == 4 && eq_ignore_case(line, "Host", 4)) {
        if (val_len == 0 || req->has_host) {
            return -1;
        }
        req->has_host = 1;
    } else if (name_len == 14 && eq_ignore_case(line, "Content-Length", 14)) {
        size_t cl = 0;
        if (req->has_content_length || parse_content_length(val, val_len, &cl) == -1) {
            return -1;
        }
        req->has_content_length = 1;
        req->content_length = cl;
    } else if (name_len == 17 && eq_ignore_case(line, "Transfer-Encoding", 17)) {
        /* V1 does not implement chunked framing yet */
        return -1;
    } else if (name_len == 10 && eq_ignore_case(line, "Connection", 10)) {
        parse_connection_header(val, val_len, &req->keep_alive);
    }
    return 0;
}

http_parser_result_t http_parse_request(http_request_t *req, const char *data,
                                        size_t len, size_t *consumed) {
    if (!req || !data || !consumed) {
        return HTTP_PARSE_ERROR;
    }
    http_request_init(req);
    *consumed = 0;

    size_t hdr_len = find_header_end(data, len);
    if (hdr_len == 0) {
        return (len >= HTTP_MAX_HEADER_SIZE) ? HTTP_PARSE_ERROR : HTTP_PARSE_NEED_MORE;
    }
    if (hdr_len > HTTP_MAX_HEADER_SIZE) {
        return HTTP_PARSE_ERROR;
    }
    req->header_length = hdr_len;

    const char *nl = memchr(data, '\n', hdr_len);
    if (!nl || nl == data || nl[-1] != '\r') {
        return HTTP_PARSE_ERROR;
    }
    size_t line_len = (size_t)((nl - 1) - data);
    if (parse_request_line(req, data, line_len) == -1) {
        return HTTP_PARSE_ERROR;
    }

    const char *pos = nl + 1;
    const char *hdr_end = data + hdr_len - 2; /* points at the final empty "\r\n" */
    while (pos < hdr_end) {
        const char *h_nl = memchr(pos, '\n', (size_t)(hdr_end - pos));
        if (!h_nl || h_nl == pos || h_nl[-1] != '\r') {
            return HTTP_PARSE_ERROR;
        }
        size_t h_len = (size_t)((h_nl - 1) - pos);
        if (parse_header_line(req, pos, h_len) == -1) {
            return HTTP_PARSE_ERROR;
        }
        pos = h_nl + 1;
    }

    if (req->version_minor == 1 && !req->has_host) {
        return HTTP_PARSE_ERROR;
    }
    if (req->content_length > SIZE_MAX - req->header_length) {
        return HTTP_PARSE_ERROR;
    }
    req->total_length = req->header_length + req->content_length;

    if (len < req->total_length) {
        return HTTP_PARSE_NEED_MORE;
    }
    *consumed = req->total_length;
    return HTTP_PARSE_OK;
}

void http_response_init(http_response_t *res) {
    if (!res) {
        return;
    }
    memset(res, 0, sizeof(*res));
}

static int parse_status_line(http_response_t *res, const char *line, size_t line_len) {
    /* Format: HTTP/1.x SP CODE [SP REASON] */
    if (line_len < 12 || memcmp(line, "HTTP/1.", 7) != 0) {
        return -1;
    }
    if (line[7] != '0' && line[7] != '1') {
        return -1;
    }
    if (line[8] != ' ') {
        return -1;
    }
    if (line[9] < '0' || line[9] > '9' ||
        line[10] < '0' || line[10] > '9' ||
        line[11] < '0' || line[11] > '9') {
        return -1;
    }
    int code = (line[9] - '0') * 100 + (line[10] - '0') * 10 + (line[11] - '0');
    if (code < 100 || code > 599) {
        return -1;
    }
    if (line_len > 12 && line[12] != ' ') {
        return -1;
    }

    res->version_minor = line[7] - '0';
    res->status_code = code;
    res->keep_alive = (res->version_minor == 1) ? 1 : 0;
    return 0;
}

static int parse_res_header_line(http_response_t *res, const char *line, size_t line_len) {
    const char *colon = memchr(line, ':', line_len);
    if (!colon || colon == line) {
        return -1;
    }
    size_t name_len = (size_t)(colon - line);
    const char *val = colon + 1;
    size_t val_len = line_len - name_len - 1;
    trim_ows(&val, &val_len);

    if (name_len == 14 && eq_ignore_case(line, "Content-Length", 14)) {
        size_t cl = 0;
        if (res->has_content_length || parse_content_length(val, val_len, &cl) == -1) {
            return -1;
        }
        res->has_content_length = 1;
        res->content_length = cl;
    } else if (name_len == 17 && eq_ignore_case(line, "Transfer-Encoding", 17)) {
        /* Chunked decoding is not implemented yet */
        return -1;
    } else if (name_len == 10 && eq_ignore_case(line, "Connection", 10)) {
        parse_connection_header(val, val_len, &res->keep_alive);
    }
    return 0;
}

http_parser_result_t http_parse_response_headers(http_response_t *res, const char *data,
                                                 size_t len, int is_head_req) {
    if (!res || !data) {
        return HTTP_PARSE_ERROR;
    }
    http_response_init(res);

    size_t hdr_len = find_header_end(data, len);
    if (hdr_len == 0) {
        return (len >= HTTP_MAX_HEADER_SIZE) ? HTTP_PARSE_ERROR : HTTP_PARSE_NEED_MORE;
    }
    if (hdr_len > HTTP_MAX_HEADER_SIZE) {
        return HTTP_PARSE_ERROR;
    }
    res->header_length = hdr_len;

    const char *nl = memchr(data, '\n', hdr_len);
    if (!nl || nl == data || nl[-1] != '\r') {
        return HTTP_PARSE_ERROR;
    }
    size_t line_len = (size_t)((nl - 1) - data);
    if (parse_status_line(res, data, line_len) == -1) {
        return HTTP_PARSE_ERROR;
    }

    const char *pos = nl + 1;
    const char *hdr_end = data + hdr_len - 2;
    while (pos < hdr_end) {
        const char *h_nl = memchr(pos, '\n', (size_t)(hdr_end - pos));
        if (!h_nl || h_nl == pos || h_nl[-1] != '\r') {
            return HTTP_PARSE_ERROR;
        }
        size_t h_len = (size_t)((h_nl - 1) - pos);
        if (parse_res_header_line(res, pos, h_len) == -1) {
            return HTTP_PARSE_ERROR;
        }
        pos = h_nl + 1;
    }

    int no_body = is_head_req ||
                  (res->status_code >= 100 && res->status_code < 200) ||
                  res->status_code == 204 ||
                  res->status_code == 304;
    if (no_body) {
        res->content_length = 0;
        res->close_delimited = 0;
    } else if (res->has_content_length) {
        if (res->content_length > SIZE_MAX - res->header_length) {
            return HTTP_PARSE_ERROR;
        }
        res->close_delimited = 0;
    } else {
        res->close_delimited = 1;
    }
    return HTTP_PARSE_OK;
}