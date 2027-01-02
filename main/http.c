#include "http.h"
#include "hal.h"
#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>

enum { MOST_THREADS = 4, STACK = 7 * 1024, LISTEN_STACK = 3 * 1024, HEAD_WAIT_S = 10 };

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static struct {
    pthread_mutex_t lock;
    pthread_t listener;
    int socket, open[MOST_THREADS];         // `open`: the sockets in use, or -1
    volatile bool stopping;
    bool running;
    void (*answer)(http_t *);
} http = {.lock = PTHREAD_MUTEX_INITIALIZER};

bool http_stopping(void) { return http.stopping; }

static bool start_thread(pthread_t *thread, void *(*work)(void *), void *data, size_t stack, bool detached) {
    (void)stack;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
#ifdef ESP_PLATFORM                         // a PC needs its own, larger stacks
    pthread_attr_setstacksize(&attributes, stack);
#endif
    if (detached) pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    const bool ok = !pthread_create(thread, &attributes, work, data);
    pthread_attr_destroy(&attributes);
    return ok;
}

static void set_wait(int socket, int seconds) {
    const struct timeval wait = {.tv_sec = seconds};
    setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
}

// ---- Reading ---------------------------------------------------------------

static const char *header(const char *head, const char *name) {
    const size_t n = strlen(name);
    for (const char *line = strstr(head, "\r\n"); line; line = strstr(line + 2, "\r\n")) {
        if (strncasecmp(line + 2, name, n) || line[2 + n] != ':') continue;
        const char *value = line + 3 + n;
        while (*value == ' ' || *value == '\t') value++;
        return value;
    }
    return NULL;
}

static const char *read_head(http_t *r) {                   // NULL, or the status that says what is wrong
    char *end = NULL;
    while (!end) {
        if (r->head_end == sizeof(r->head) - 1) return "431 Request Header Fields Too Large";
        const int n = recv(r->socket, r->head + r->head_end, sizeof(r->head) - 1 - r->head_end, 0);
        if (n <= 0) return "";
        r->head_end += n;
        r->head[r->head_end] = 0;
        end = strstr(r->head, "\r\n\r\n");
    }
    end[2] = 0;                                             // keeps the last line's end
    r->head_at = end + 4 - r->head;
    const char *length = header(r->head, "Content-Length"), *expect = header(r->head, "Expect");
    if (header(r->head, "Transfer-Encoding")) return "411 Length Required";
    if (length) {
        char *stop;
        r->length = strtoull(length, &stop, 10);
        if (*length < '0' || *length > '9' || *stop != '\r') return "400 Bad Request";
    }
    r->left = r->length;
    if (expect && !strncasecmp(expect, "100-continue", 12)) http_send(r->socket, "HTTP/1.1 100 Continue\r\n\r\n", 25);
    char *method_end = strchr(r->head, ' '), *path = method_end ? method_end + 1 : NULL;
    char *path_end = path ? strpbrk(path, " \r") : NULL;
    if (!path_end || *path_end != ' ' || *path != '/' || method_end - r->head >= (int)sizeof(r->method)) return "400 Bad Request";
    *method_end = *path_end = 0;
    strcpy(r->method, r->head);
    r->query = strchr(path, '?');
    if (r->query) *r->query++ = 0;
    if (strlen(path) >= sizeof(r->path)) return "404 Not Found";
    strcpy(r->path, path);
    if (!length && !strcmp(r->method, "PUT")) return "411 Length Required";   // else a file without its contents
    return NULL;
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
}

bool http_value(const http_t *r, const char *name, char *out, size_t size) {
    const size_t n = strlen(name);
    out[0] = 0;
    for (const char *p = r->query; p && *p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL) {
        if (strncmp(p, name, n) || p[n] != '=') continue;
        size_t used = 0;
        for (p += n + 1; *p && *p != '&'; p++) {
            char c = *p == '+' ? ' ' : *p;
            if (c == '%') {
                const int high = hex(p[1]), low = high < 0 ? -1 : hex(p[2]);
                if (low < 0 || !(c = high << 4 | low)) break;
                p += 2;
            }
            if (used + 1 >= size) break;
            out[used++] = c;
        }
        out[used] = 0;
        if (!*p || *p == '&') return true;
        out[0] = 0;
        return false;
    }
    return false;
}

size_t http_read(http_t *r, void *out, size_t size) {
    size_t done = 0;
    if (size > r->left) size = r->left;
    while (done < size) {
        const size_t early = r->head_end - r->head_at;
        int n;
        if (early) {
            n = early < size - done ? early : size - done;
            memcpy((char *)out + done, r->head + r->head_at, n);
            r->head_at += n;
        } else n = recv(r->socket, (char *)out + done, size - done, 0);
        if (n <= 0 || http.stopping) return 0;
        done += n;
        r->left -= n;
    }
    return done;
}

bool http_gone(int socket) {
    char c;
    const int n = recv(socket, &c, 1, MSG_PEEK | MSG_DONTWAIT);
    return !n || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK);
}

// ---- Answering -------------------------------------------------------------

bool http_send(int socket, const void *data, size_t size) {
    for (size_t done = 0; done < size;) {
        const int n = send(socket, (const char *)data + done, size - done, MSG_NOSIGNAL);
        if (n <= 0 || http.stopping) return false;
        done += n;
    }
    return true;
}

bool http_print(http_t *r, const char *format, ...) {
    char text[384];
    va_list values;
    va_start(values, format);
    const int n = vsnprintf(text, sizeof(text), format, values);
    va_end(values);
    return n >= 0 && http_send(r->socket, text, n < (int)sizeof(text) ? n : (int)sizeof(text) - 1);
}

void http_text(http_t *r, const char *text) {
    char out[256];
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        if (n > sizeof(out) - 8) {
            http_send(r->socket, out, n);
            n = 0;
        }
        if (*p < 32 || *p == '"' || *p == '\\') n += sprintf(out + n, "\\u%04x", *p);
        else out[n++] = *p;
    }
    http_send(r->socket, out, n);
}

void http_begin(http_t *r, const char *status, const char *type, int64_t length, const char *more) {
    http_print(r, "HTTP/1.1 %s\r\nContent-Type: %s\r\nConnection: close\r\nCache-Control: no-store\r\n"
                  "X-Content-Type-Options: nosniff\r\n", status, type);
    if (length >= 0) http_print(r, "Content-Length: %lld\r\n", (long long)length);
    if (more) http_send(r->socket, more, strlen(more));
    http_send(r->socket, "\r\n", 2);
}

void http_answer(http_t *r, const char *status, const char *json) {
    http_begin(r, status, "application/json", strlen(json), NULL);
    http_send(r->socket, json, strlen(json));
}

// ---- Connections -----------------------------------------------------------

static void *serve(void *place) {
    int *const open = place;
    http_t *r = calloc(1, sizeof(*r));
    if (r) {
        r->socket = *open;
        set_wait(r->socket, HEAD_WAIT_S);
        const char *problem = read_head(r);
        set_wait(r->socket, HTTP_WAIT_S);
        if (!problem) http.answer(r);
        else if (*problem) http_answer(r, problem, "{}");
        // Closing with unread data would cut off the answer, so take in what is still on its way.
        shutdown(r->socket, SHUT_WR);
        set_wait(r->socket, 1);
        for (int64_t until = hal_ms() + 2000; !http.stopping && hal_ms() < until;)
            if (recv(r->socket, r->head, sizeof(r->head), 0) <= 0) break;
        free(r);
    }
    pthread_mutex_lock(&http.lock);
    close(*open);
    *open = -1;
    pthread_mutex_unlock(&http.lock);
    return NULL;
}

static int *free_place(void) {
    for (unsigned i = 0; i < MOST_THREADS; i++) if (http.open[i] < 0) return &http.open[i];
    return NULL;
}

static void *listen_loop(void *unused) {
    (void)unused;
    while (!http.stopping) {
        int *place = free_place();                          // only this thread takes places
        fd_set ready;
        struct timeval wait = {.tv_usec = place ? 200000 : 20000};
        FD_ZERO(&ready);
        if (place) FD_SET(http.socket, &ready);
        if (select(http.socket + 1, &ready, NULL, NULL, &wait) <= 0 || !place) continue;
        const int socket = accept(http.socket, NULL, NULL);
        if (socket < 0) continue;
        const int yes = 1;
        setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
        pthread_mutex_lock(&http.lock);
        *place = socket;
        pthread_mutex_unlock(&http.lock);
        pthread_t thread;
        if (start_thread(&thread, serve, place, STACK, true)) continue;
        pthread_mutex_lock(&http.lock);                     // out of memory: the browser tries again
        close(socket);
        *place = -1;
        pthread_mutex_unlock(&http.lock);
    }
    return NULL;
}

bool http_start(unsigned port, void (*answer)(http_t *)) {
    if (http.running) return true;
    http.answer = answer;
    http.stopping = false;
    for (unsigned i = 0; i < MOST_THREADS; i++) http.open[i] = -1;
    http.socket = socket(AF_INET, SOCK_STREAM, 0);
    if (http.socket < 0) return false;
    const int yes = 1;
    setsockopt(http.socket, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    const struct sockaddr_in here = {.sin_family = AF_INET, .sin_port = htons(port), .sin_addr.s_addr = htonl(INADDR_ANY)};
    http.running = !bind(http.socket, (const struct sockaddr *)&here, sizeof(here)) && !listen(http.socket, 5) &&
                   start_thread(&http.listener, listen_loop, NULL, LISTEN_STACK, false);
    if (!http.running) close(http.socket);
    return http.running;
}

void http_stop(void) {
    if (!http.running) return;
    http.stopping = true;
    pthread_join(http.listener, NULL);
    for (bool busy = true; busy;) {
        busy = false;
        pthread_mutex_lock(&http.lock);
        for (unsigned i = 0; i < MOST_THREADS; i++) if (http.open[i] >= 0) {
            shutdown(http.open[i], SHUT_RDWR);
            busy = true;
        }
        pthread_mutex_unlock(&http.lock);
        if (busy) usleep(20000);
    }
    close(http.socket);
    http.running = false;
}
