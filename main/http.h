#pragma once
// A small HTTP/1.1 server: one thread for each request, one request for each connection. The caller answers.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { HTTP_BLOCK = 8192, HTTP_WAIT_S = 60 };       // HTTP_BLOCK: a whole number of card sectors

typedef struct {
    int socket;
    char method[8], path[48];
    char *query;                            // still encoded
    uint64_t length, left;                  // of the body
    char head[2048];                        // the request, then the start of the body
    size_t head_at, head_end;               // body bytes in `head`
} http_t;

bool http_start(unsigned port, void (*answer)(http_t *));
void http_stop(void);                       // cuts all connections, and waits for their threads
bool http_stopping(void);

bool http_value(const http_t *request, const char *name, char *out, size_t size);     // decoded; false when missing or too long
size_t http_read(http_t *request, void *out, size_t size);     // fills `out` unless the body ends; 0 at its end or an error
bool http_send(int socket, const void *data, size_t size);
bool http_print(http_t *request, const char *format, ...) __attribute__((format(printf, 2, 3)));
void http_text(http_t *request, const char *text);             // as part of a JSON string, without the quotes
void http_begin(http_t *request, const char *status, const char *type, int64_t length, const char *more);   // `more`: extra header lines
void http_answer(http_t *request, const char *status, const char *json);
bool http_gone(int socket);                 // the other side closed it
