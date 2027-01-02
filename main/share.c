#include "share.h"
#include "hal.h"
#include "http.h"
#include "library.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef SHARE_PORT
#define SHARE_PORT 80
#endif

enum { NAME_LEN = 200, MOST_DEPTH = 3, MOST_UPLOADS = 2, WRONG_CODE_MS = 1000 };    // MOST_DEPTH: as deep as books are counted
static const char PART[] = ".epub.part";                    // the end of an unfinished file's name
static const uint64_t MOST_BYTES = 0xffffffff;              // what FAT32 can hold in one file

extern const uint8_t page_start[], page_end[];              // web/page.S

typedef enum { CHANGE_NONE, CHANGE_ASKED, CHANGE_DONE } change_state_t;

static struct {
    pthread_mutex_t lock, wrong, change;                    // `change`: one at a time
    char books[PATH_CAP_MAX], code[SHARE_CODE_LEN + 1];
    const share_hooks_t *hooks;
    unsigned uploads;
    share_status_t status;
    struct { change_state_t state; const char *from, *to, *problem; } asked;    // `to` NULL: delete
} share = {.lock = PTHREAD_MUTEX_INITIALIZER, .wrong = PTHREAD_MUTEX_INITIALIZER, .change = PTHREAD_MUTEX_INITIALIZER};

static void lock(void) { pthread_mutex_lock(&share.lock); }
static void unlock(void) { pthread_mutex_unlock(&share.lock); }

// ---- Names and folders -----------------------------------------------------

// Every card and computer accepts it, and it is not hidden.
static bool good_name(const char *name, size_t length) {
    if (!length || length >= NAME_LEN || name[0] == '.' || name[0] == ' ' || name[length - 1] == '.' || name[length - 1] == ' ') return false;
    for (size_t i = 0; i < length; i++)
        if ((unsigned char)name[i] < 32 || name[i] == 127 || strchr("\\/:*?\"<>|", name[i])) return false;
    return true;
}

static bool ends_with(const char *name, const char *ending) {
    const size_t n = strlen(name), e = strlen(ending);
    return n > e && !strcasecmp(name + n - e, ending);
}

// The value `name` of a request as a path in the books folder; empty is that folder itself. `folders`: at most so deep.
static bool asked_path(const http_t *r, const char *name, char out[PATH_CAP_MAX], unsigned folders) {
    char asked[PATH_CAP_MAX];
    if (!http_value(r, name, asked, sizeof(asked))) return false;
    unsigned depth = 0;
    for (const char *part = asked; *part; depth++) {
        const size_t n = strcspn(part, "/");
        if (!good_name(part, n)) return false;
        part += n;
        if (*part && !*++part) return false;                // ends in a slash
    }
    return depth <= folders && snprintf(out, PATH_CAP_MAX, "%s%s%s", share.books, *asked ? "/" : "", asked) < PATH_CAP_MAX;
}

static bool is_folder(const char *path) {
    struct stat info;
    return !stat(path, &info) && S_ISDIR(info.st_mode);
}

// Calls `visit` for everything in `folder` and the folders below. `path` is the only copy, to save memory.
typedef struct { void (*visit)(const char *path, bool folder, void *data); void *data; } visitor_t;
static void walk(char path[PATH_CAP_MAX], unsigned depth, const visitor_t *v) {
    DIR *dir = opendir(path);
    const size_t length = strlen(path);
    for (struct dirent *item; dir && !http_stopping() && (item = readdir(dir));) {
        if (item->d_name[0] == '.' || snprintf(path + length, PATH_CAP_MAX - length, "/%s", item->d_name) >= (int)(PATH_CAP_MAX - length)) continue;
        const bool folder = item->d_type == DT_DIR;
        v->visit(path, folder, v->data);
        if (folder && depth) walk(path, depth - 1, v);
    }
    path[length] = 0;
    if (dir) closedir(dir);
}

// ---- Answers ---------------------------------------------------------------

static void fail(http_t *r, const char *status, const char *reason) {      // the page shows `reason`
    char json[96];
    snprintf(json, sizeof(json), "{\"error\":\"%s\"}", reason);
    http_answer(r, status, json);
}
static void not_found(http_t *r) { fail(r, "404 Not Found", "It is not there any more"); }
static void bad_name(http_t *r) { fail(r, "400 Bad Request", "That name is not possible"); }

static void tell_state(http_t *r) {
    http_begin(r, "200 OK", "application/json", -1, NULL);
    http_print(r, "{\"free\":%llu,\"books\":\"", (unsigned long long)hal_sd_free());
    http_text(r, path_name(share.books));
    http_print(r, "\"}");
}

// The sub-folders and EPUBs of one folder.
static void list_folder(http_t *r) {
    char path[PATH_CAP_MAX];
    DIR *dir = asked_path(r, "path", path, MOST_DEPTH) ? opendir(path) : NULL;
    if (!dir) return not_found(r);
    http_begin(r, "200 OK", "application/json", -1, NULL);
    http_print(r, "{\"items\":[");
    const size_t length = strlen(path);
    const char *between = "";
    for (struct dirent *item; !http_stopping() && (item = readdir(dir));) {
        const bool folder = item->d_type == DT_DIR;
        if (!good_name(item->d_name, strlen(item->d_name)) || (!folder && !ends_with(item->d_name, ".epub")) ||
            snprintf(path + length, sizeof(path) - length, "/%s", item->d_name) >= (int)(sizeof(path) - length)) continue;
        if (!http_print(r, "%s{\"name\":\"", between)) break;
        http_text(r, item->d_name);
        if (folder) {
            lock();
            const bool category = share.hooks->is_category(path);
            unlock();
            http_print(r, "\",\"folder\":true,\"category\":%s,\"books\":%u}", category ? "true" : "false", library_books(path, 2));
        } else http_print(r, "\",\"size\":%lu}", (unsigned long)path_size(path));
        between = ",";
    }
    closedir(dir);
    http_print(r, "]}");
}

typedef struct { http_t *r; const char *between; } folders_t;

static void tell_folder(const char *path, bool folder, void *data) {
    folders_t *f = data;
    if (!folder) return;
    http_print(f->r, "%s\"", f->between);
    http_text(f->r, path + strlen(share.books) + 1);
    http_print(f->r, "\"");
    f->between = ",";
}

static void list_folders(http_t *r) {                       // all of them, to choose one
    char path[PATH_CAP_MAX];
    folders_t folders = {r, ""};
    strcpy(path, share.books);
    http_begin(r, "200 OK", "application/json", -1, NULL);
    http_print(r, "{\"folders\":[");
    walk(path, MOST_DEPTH - 1, &(visitor_t){tell_folder, &folders});
    http_print(r, "]}");
}

static void make_folder(http_t *r) {
    char path[PATH_CAP_MAX];
    if (!asked_path(r, "path", path, MOST_DEPTH)) return bad_name(r);
    if (mkdir(path, 0775) && !is_folder(path)) return fail(r, "500 Internal Server Error", "The card did not accept it");
    http_answer(r, "200 OK", "{}");
}

// ---- Adding a book ---------------------------------------------------------

static bool begin_upload(const char *name, uint64_t total) {
    lock();
    const bool room = share.uploads < MOST_UPLOADS;
    if (room) {
        if (!share.uploads++) share.status.done = share.status.total = 0;
        share.status.total += total;
        snprintf(share.status.name, sizeof(share.status.name), "%s", name);
    }
    unlock();
    return room;
}

static void received(size_t bytes) {
    lock();
    share.status.done += bytes;
    share.status.used = hal_ms();
    unlock();
}

static void end_upload(bool saved) {
    lock();
    if (!--share.uploads) share.status.name[0] = 0;
    share.status.saved += saved;
    unlock();
}

// Under another name until it is complete, so a book is never half there. NULL, or what went wrong.
static const char *save_body(http_t *r, const char *path) {
    char part[PATH_CAP_MAX + 8];
    snprintf(part, sizeof(part), "%.*s%s", (int)(strlen(path) - strlen(".epub")), path, PART);
    uint8_t *block = malloc(HTTP_BLOCK);
    if (!block) return "The Cardputer is busy. Try again in a moment";
    const int file = open(part, O_WRONLY | O_CREAT | O_EXCL, 0664);
    const char *problem = file >= 0 ? NULL : errno == EEXIST ? "Someone else is sending it now" : "The card did not accept it";
    for (bool first = true; !problem && r->left; first = false) {
        const size_t n = http_read(r, block, HTTP_BLOCK);
        if (!n) problem = "The connection was lost";
        else if (first && (n < 4 || memcmp(block, "PK\3\4", 4))) problem = "This is not an EPUB inside";
        else if (write(file, block, n) != (ssize_t)n) problem = "The card did not accept it";
        received(n);
    }
    free(block);
    if (file < 0) return problem;
    if (close(file) && !problem) problem = "The card did not accept it";
    if (!problem && rename(part, path)) problem = "The card did not accept it";
    if (problem) unlink(part);
    return problem;
}

static void take_book(http_t *r) {
    char path[PATH_CAP_MAX], folder[PATH_CAP_MAX];
    if (!asked_path(r, "path", path, MOST_DEPTH + 1) || !strcmp(path, share.books)) return bad_name(r);
    if (!ends_with(path, ".epub")) return fail(r, "415 Unsupported Media Type", "Only .epub files can be added");
    strcpy(folder, path);
    path_parent(folder);
    if (!is_folder(folder)) return fail(r, "404 Not Found", "That folder is gone");
    if (path_exists(path)) return fail(r, "409 Conflict", "Already in this folder");
    if (!r->length) return fail(r, "400 Bad Request", "The file is empty");
    if (r->length >= MOST_BYTES) return fail(r, "413 Content Too Large", "Too large for the card");
    if (r->length + (1 << 20) > hal_sd_free()) return fail(r, "507 Insufficient Storage", "The SD card is full");
    if (!begin_upload(path_name(path), r->length)) return fail(r, "503 Service Unavailable", "The Cardputer is busy. Try again in a moment");
    const char *problem = save_body(r, path);
    end_upload(!problem);
    if (problem) return fail(r, "500 Internal Server Error", problem);
    http_answer(r, "200 OK", "{}");
}

// ---- Changes ---------------------------------------------------------------

// Hands a change to the app's task and waits for it.
static void change(http_t *r, const char *from, const char *to) {
    const char *problem = "Sharing was stopped";
    pthread_mutex_lock(&share.change);
    lock();
    share.asked.from = from;
    share.asked.to = to;
    share.asked.state = CHANGE_ASKED;
    unlock();
    for (bool waiting = true; waiting;) {
        usleep(10000);
        lock();
        if (share.asked.state == CHANGE_DONE) problem = share.asked.problem;
        waiting = share.asked.state == CHANGE_ASKED && !http_stopping();
        if (!waiting) share.asked.state = CHANGE_NONE;
        unlock();
    }
    pthread_mutex_unlock(&share.change);
    if (problem) fail(r, "409 Conflict", problem);
    else http_answer(r, "200 OK", "{}");
}

void share_work(void) {
    lock();
    if (share.asked.state == CHANGE_ASKED) {
        share.asked.problem = share.asked.to ? share.hooks->move(share.asked.from, share.asked.to) : share.hooks->remove(share.asked.from);
        share.asked.state = CHANGE_DONE;
    }
    unlock();
}

// Moves a book or folder, or gives a folder another name. A book keeps its name, because its saved place depends on it.
static void move_item(http_t *r) {
    char from[PATH_CAP_MAX], to[PATH_CAP_MAX], above[PATH_CAP_MAX];
    if (!asked_path(r, "from", from, MOST_DEPTH + 1) || !strcmp(from, share.books) || !path_exists(from)) return not_found(r);
    const bool folder = is_folder(from);
    if (!asked_path(r, "to", to, folder ? MOST_DEPTH : MOST_DEPTH + 1) || !strcmp(to, share.books)) return bad_name(r);
    if (!folder && strcmp(path_name(from), path_name(to))) return bad_name(r);
    if (!folder && !ends_with(from, ".epub")) return not_found(r);
    strcpy(above, to);
    path_parent(above);
    if (!is_folder(above)) return fail(r, "404 Not Found", "That folder is gone");
    const size_t n = strlen(from);
    if (folder && !strncasecmp(above, from, n) && (!above[n] || above[n] == '/')) return fail(r, "409 Conflict", "A folder cannot go into itself");
    if (!strcmp(from, to)) return http_answer(r, "200 OK", "{}");
    change(r, from, to);
}

static void delete_folder(http_t *r) {                      // only an empty one; books are never deleted
    char path[PATH_CAP_MAX];
    if (!asked_path(r, "path", path, MOST_DEPTH) || !strcmp(path, share.books) || !is_folder(path)) return not_found(r);
    change(r, path, NULL);
}

// ---- Requests --------------------------------------------------------------

static bool knows_code(const http_t *r) {                   // takes equally long wherever the codes differ
    char code[16];
    http_value(r, "code", code, sizeof(code));
    unsigned different = strlen(code) != SHARE_CODE_LEN;
    for (unsigned i = 0; !different && i < SHARE_CODE_LEN; i++) different |= code[i] ^ share.code[i];
    if (!different) return true;
    pthread_mutex_lock(&share.wrong);                       // one guess a second, from all devices together
    usleep(WRONG_CODE_MS * 1000);
    pthread_mutex_unlock(&share.wrong);
    return false;
}

static void answer(http_t *r) {
    static const struct { const char *method, *path; void (*work)(http_t *); } routes[] = {
        {"GET", "/api/state", tell_state}, {"GET", "/api/files", list_folder}, {"GET", "/api/folders", list_folders},
        {"PUT", "/api/book", take_book}, {"POST", "/api/folder", make_folder}, {"DELETE", "/api/folder", delete_folder},
        {"POST", "/api/move", move_item}};
    if (!strcmp(r->path, "/") && !strcmp(r->method, "GET")) {
        http_begin(r, "200 OK", "text/html; charset=utf-8", page_end - page_start,
                   "Content-Encoding: gzip\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n");
        http_send(r->socket, page_start, page_end - page_start);
        return;
    }
    if (strncmp(r->path, "/api/", 5)) return http_answer(r, "404 Not Found", "{}");
    if (!knows_code(r)) return http_answer(r, "403 Forbidden", "{}");
    lock();
    share.status.used = hal_ms();
    unlock();
    for (unsigned i = 0; i < sizeof(routes) / sizeof(routes[0]); i++)
        if (!strcmp(r->path, routes[i].path) && !strcmp(r->method, routes[i].method)) return routes[i].work(r);
    http_answer(r, "404 Not Found", "{}");
}

// ---- Starting and stopping -------------------------------------------------

static void sweep(const char *path, bool folder, void *unused) {       // left when the power went during an upload
    (void)unused;
    if (!folder && ends_with(path, PART)) unlink(path);
}

bool share_start(const char *books, const char *code, const share_hooks_t *hooks) {
    char path[PATH_CAP_MAX];
    snprintf(share.books, sizeof(share.books), "%s", books);
    snprintf(share.code, sizeof(share.code), "%s", code);
    share.hooks = hooks;
    share.uploads = 0;
    share.asked.state = CHANGE_NONE;
    share.status = (share_status_t){.used = hal_ms()};
    strcpy(path, books);
    walk(path, MOST_DEPTH, &(visitor_t){sweep, NULL});
    return http_start(SHARE_PORT, answer);
}

void share_stop(void) { http_stop(); }

share_status_t share_status(void) {
    lock();
    const share_status_t status = share.status;
    unlock();
    return status;
}
