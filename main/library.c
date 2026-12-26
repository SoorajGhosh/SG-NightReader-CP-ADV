#include "library.h"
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

bool library_join(char out[PATH_CAP_MAX], const char *name) {
    const int n = snprintf(out, PATH_CAP_MAX, "%s/%s", library.path, name);
    return n > 0 && n < PATH_CAP_MAX;
}

void library_close(void) {
    for (unsigned i = 0; i < library.count; i++) free(library.entries[i].name);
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
    return a->folder != b->folder ? b->folder - a->folder : natural(a->name, b->name);
}

static bool is_epub(const char *name) {
    const size_t n = strlen(name);
    return n > 5 && !strcasecmp(name + n - 5, ".epub");
}

bool library_open(const char *path) {
    char wanted[PATH_CAP_MAX];
    snprintf(wanted, sizeof(wanted), "%s", path);       // `path` may be library.path itself
    library_close();
    strcpy(library.path, wanted);
    DIR *dir = opendir(library.path);
    if (!dir) return false;
    unsigned capacity = 0;
    for (struct dirent *item; library.count < MAX_ENTRIES && (item = readdir(dir));) {
        char full[PATH_CAP_MAX];
        struct stat info;
        if (item->d_name[0] == '.' || (item->d_type != DT_DIR && !is_epub(item->d_name)) ||
            !library_join(full, item->d_name)) continue;
        const bool folder = item->d_type == DT_DIR;
        if (folder && !strcmp(item->d_name, "System Volume Information")) continue;
        if (library.count == capacity) {
            entry_t *grown = realloc(library.entries, (capacity += 32) * sizeof(*grown));
            if (!grown) break;
            library.entries = grown;
        }
        char *name = strdup(item->d_name);
        if (!name) break;
        library.entries[library.count++] = (entry_t){
            .name = name, .folder = folder, .progress = -2,
            .size = !folder && !stat(full, &info) ? info.st_size : 0};
    }
    closedir(dir);
    if (library.count) qsort(library.entries, library.count, sizeof(entry_t), compare);
    return true;
}

int library_find(const char *name) {
    for (unsigned i = 0; i < library.count; i++)
        if (!strcmp(library.entries[i].name, name)) return i;
    return -1;
}
