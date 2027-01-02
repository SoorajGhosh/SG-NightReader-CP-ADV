#include "library.h"
#include "hal.h"
#include "order.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

enum { MAX_ENTRIES = 400 };

static struct {
    char path[PATH_CAP_MAX];
    entry_t *entries;
    unsigned count;
} library;

const char *library_path(void) { return library.path; }
unsigned library_count(void) { return library.count; }
entry_t *library_entry(unsigned index) { return &library.entries[index]; }

bool path_join(char out[PATH_CAP_MAX], const char *folder, const char *name) {
    const int n = snprintf(out, PATH_CAP_MAX, "%s/%s", folder, name);
    return n > 0 && n < PATH_CAP_MAX;
}

const char *path_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

void path_parent(char *path) {
    char *slash = strrchr(path, '/');
    if (slash) *slash = 0;
}

bool path_exists(const char *path) {
    struct stat info;
    return !stat(path, &info);
}

uint32_t path_size(const char *path) {
    struct stat info;
    return stat(path, &info) ? 0 : info.st_size;
}

void library_close(void) {
    for (unsigned i = 0; i < library.count; i++) {
        free(library.entries[i].name);
        free(library.entries[i].only);
    }
    free(library.entries);
    library.entries = NULL;
    library.count = 0;
}

// "Vol. 2" sorts before "Vol. 10".
static int natural(const char *a, const char *b) {
    while (*a && *b) {
        if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
            char *end_a, *end_b;
            const unsigned long x = strtoul(a, &end_a, 10), y = strtoul(b, &end_b, 10);
            if (x != y) return x < y ? -1 : 1;
            a = end_a;
            b = end_b;
        } else {
            const int x = tolower((unsigned char)*a++), y = tolower((unsigned char)*b++);
            if (x != y) return x - y;
        }
    }
    return (unsigned char)*a - (unsigned char)*b;
}

static int compare(const void *left, const void *right) {
    const entry_t *a = left, *b = right;
    if (a->folder != b->folder) return b->folder - a->folder;
    if (a->place != b->place) return !a->place ? 1 : !b->place ? -1 : a->place - b->place;
    return natural(a->name, b->name);
}

static bool ends_with(const char *name, const char *extension) {
    const size_t n = strlen(name), e = strlen(extension);
    return n > e && !strcasecmp(name + n - e, extension);
}

static bool is_epub(const char *name) { return ends_with(name, ".epub"); }

static bool is_picture(const char *name) {
    return ends_with(name, ".jpg") || ends_with(name, ".jpeg") || ends_with(name, ".png");
}

static bool skipped(const char *name) {
    return name[0] == '.' || !strcmp(name, "System Volume Information");
}

static void sort(void) {
    if (library.count) qsort(library.entries, library.count, sizeof(entry_t), compare);
}

void library_sort_by_name(void) {
    for (unsigned i = 0; i < library.count; i++) library.entries[i].place = 0;
    sort();
}

void library_swap(unsigned a, unsigned b) {
    const entry_t kept = library.entries[a];
    library.entries[a] = library.entries[b];
    library.entries[b] = kept;
}

static void set_place(const char *name, unsigned number) {
    const int at = library_find(name);
    if (at >= 0) library.entries[at].place = number;
}

bool library_open(const char *path, unsigned what, const settings_t *hidden) {
    char wanted[PATH_CAP_MAX];
    snprintf(wanted, sizeof(wanted), "%s", path);       // `path` may be library.path itself
    library_close();
    strcpy(library.path, wanted);
    DIR *dir = opendir(library.path);
    if (!dir) return false;
    unsigned capacity = 0;
    for (struct dirent *item; library.count < MAX_ENTRIES && (item = readdir(dir));) {
        const char *name = item->d_name;
        const bool folder = item->d_type == DT_DIR;
        const bool wanted_kind = folder ? what & LIST_FOLDERS :
                                 (what & LIST_BOOKS && is_epub(name)) || (what & LIST_PICTURES && is_picture(name)) ||
                                 (what & LIST_RAW && ends_with(name, ".raw")) || (what & LIST_SOUNDS && ends_with(name, ".wav"));
        char full[PATH_CAP_MAX];
        if (!wanted_kind || skipped(name) || !path_join(full, library.path, name) ||
            (folder && hidden && store_category(hidden, name) >= 0)) continue;
        if (library.count == capacity) {
            entry_t *grown = realloc(library.entries, (capacity += 32) * sizeof(*grown));
            if (!grown) break;
            library.entries = grown;
        }
        char *copy = strdup(name);
        if (!copy) break;
        library.entries[library.count++] = (entry_t){.name = copy, .folder = folder, .progress = -2, .books = -1};
    }
    closedir(dir);
    if (library.count) order_read(library.path + strlen(hal_sd_root()), set_place);
    sort();
    return true;
}

int library_find(const char *name) {
    for (unsigned i = 0; i < library.count; i++)
        if (!strcmp(library.entries[i].name, name)) return i;
    return -1;
}

// ---- Counting ----------------------------------------------------------------

typedef struct { unsigned books, folders; char *first; } tally_t;

static void tally(const char *path, unsigned depth, tally_t *t) {
    DIR *dir = opendir(path);
    if (!dir) return;
    for (struct dirent *item; (item = readdir(dir));) {
        if (skipped(item->d_name)) continue;
        if (item->d_type != DT_DIR) {
            if (!is_epub(item->d_name)) continue;
            if (!t->books++) t->first = strdup(item->d_name);
            continue;
        }
        t->folders++;
        char *inside = depth ? malloc(PATH_CAP_MAX) : NULL;
        if (inside && path_join(inside, path, item->d_name)) {
            tally_t below = {0};
            tally(inside, depth - 1, &below);
            free(below.first);
            t->books += below.books;
        }
        free(inside);
    }
    closedir(dir);
}

unsigned library_books(const char *path, unsigned depth) {
    tally_t t = {0};
    tally(path, depth, &t);
    free(t.first);
    return t.books;
}

void library_look_up(entry_t *entry, bool category) {
    if (entry->progress != -2) return;
    entry->progress = -1;
    char path[PATH_CAP_MAX];
    if (!path_join(path, library.path, entry->name)) return;
    if (entry->folder) {
        tally_t t = {0};
        tally(path, 2, &t);
        entry->books = t.books;
        if (t.books == 1 && !t.folders && t.first && !category) entry->only = t.first;
        else free(t.first);
        char book[PATH_CAP_MAX];
        if (!entry->only || !path_join(book, path, entry->only)) return;
        strcpy(path, book);
    }
    entry->size = path_size(path);
    entry->progress = store_progress(path_name(path), entry->size);
}

void library_visit(const char *path, unsigned depth, void (*visit)(const char *, uint32_t)) {
    DIR *dir = opendir(path);
    char *inside = malloc(PATH_CAP_MAX);
    for (struct dirent *item; dir && inside && (item = readdir(dir));) {
        if (skipped(item->d_name) || !path_join(inside, path, item->d_name)) continue;
        if (item->d_type == DT_DIR) {
            if (depth) library_visit(inside, depth - 1, visit);
        } else if (is_epub(item->d_name)) visit(inside, path_size(inside));
    }
    free(inside);
    if (dir) closedir(dir);
}
