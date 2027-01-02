#pragma once
// The web server for the books folder: adding EPUBs, making folders, and moving books between them.
#include <stdbool.h>
#include <stdint.h>

enum { SHARE_CODE_LEN = 6 };

typedef struct {
    unsigned saved;                         // books added since the start
    char name[64];                          // on its way now; empty when nothing is
    uint64_t done, total;
    int64_t used;                           // when a page last asked for something, in hal_ms()
} share_status_t;

// What changes the app's own records as well. Run by share_work(), so in the app's task; NULL, or what went wrong.
typedef struct {
    const char *(*move)(const char *from, const char *to);
    const char *(*remove)(const char *folder);
    bool (*is_category)(const char *folder);            // called from a server thread, never during the other two
} share_hooks_t;

// Only who knows `code` can use more than the empty page. Returns false when the port cannot be opened.
bool share_start(const char *books, const char *code, const share_hooks_t *hooks);
void share_work(void);                      // call often
void share_stop(void);                      // ends all transfers; unfinished files are removed
share_status_t share_status(void);
