// order.txt: a line with the folder, then "- name" for each thing in it.
#include "order.h"
#include "store.h"
#include <string.h>

enum { LINE = PATH_CAP_MAX + 8 };
static const char FILE_NAME[] = "order";

void order_read(const char *folder, void (*place)(const char *, unsigned)) {
    FILE *file = store_read_text(FILE_NAME);
    if (!file) return;
    char line[LINE];
    unsigned number = 0;
    for (bool here = false; store_line(file, line, sizeof(line));) {
        if (line[0] == '/') {
            if (here) break;
            here = !strcmp(line, folder);
        } else if (here && !strncmp(line, "- ", 2)) place(line + 2, ++number);
    }
    fclose(file);
}

// Copies every folder but `folder` from the file in use.
static void copy_others(FILE *to, const char *folder) {
    FILE *from = store_read_text(FILE_NAME);
    if (!from) return;
    char line[LINE];
    for (bool keep = false; store_line(from, line, sizeof(line));) {
        if (line[0] == '/') keep = strcmp(line, folder) != 0;
        if (keep) fprintf(to, "%s\n", line);
    }
    fclose(from);
}

bool order_save(const char *folder, unsigned count, const char *(*name)(unsigned)) {
    FILE *file = store_write_text(FILE_NAME);
    if (!file) return false;
    copy_others(file, folder);
    if (count) fprintf(file, "%s\n", folder);
    for (unsigned i = 0; i < count; i++) fprintf(file, "- %s\n", name(i));
    return store_commit_text(file, FILE_NAME);
}

static bool within(const char *path, const char *folder) {
    const size_t n = strlen(folder);
    return !strncmp(path, folder, n) && (!path[n] || path[n] == '/');
}

static bool splits_into(const char *path, const char *folder, const char *name) {
    const size_t n = strlen(folder);
    return !strncmp(path, folder, n) && path[n] == '/' && !strcmp(path + n + 1, name);
}

static bool mentioned(const char *path) {
    FILE *file = store_read_text(FILE_NAME);
    if (!file) return false;
    char line[LINE], folder[LINE] = "";
    bool found = false;
    while (!found && store_line(file, line, sizeof(line))) {
        if (line[0] == '/') found = within(strcpy(folder, line), path);
        else found = !strncmp(line, "- ", 2) && splits_into(path, folder, line + 2);
    }
    fclose(file);
    return found;
}

void order_moved(const char *from, const char *to) {
    if (!mentioned(from)) return;                       // spares the card a write for most moves
    FILE *old = store_read_text(FILE_NAME), *file = old ? store_write_text(FILE_NAME) : NULL;
    if (!file) {
        if (old) fclose(old);
        return;
    }
    char line[LINE], folder[LINE] = "";
    const char *slash = strrchr(to, '/'), *name = slash ? slash + 1 : to;
    while (store_line(old, line, sizeof(line))) {
        if (line[0] == '/') {
            strcpy(folder, line);
            if (within(line, from)) fprintf(file, "%s%s\n", to, line + strlen(from));
            else fprintf(file, "%s\n", line);
        } else if (strncmp(line, "- ", 2) || !splits_into(from, folder, line + 2)) fprintf(file, "%s\n", line);
        // Renamed in its folder: it keeps its place. Gone to another one: it has none there yet.
        else if (splits_into(to, folder, name)) fprintf(file, "- %s\n", name);
    }
    fclose(old);
    store_commit_text(file, FILE_NAME);
}
