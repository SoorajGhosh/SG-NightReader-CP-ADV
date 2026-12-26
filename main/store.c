#include "store.h"
#include "hal.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { MAGIC = 0x3152524e, PATH = 96 };     // "NRR1"

typedef struct { uint32_t magic, size, check; } header_t;

static char book_file[24];

static uint32_t hash(uint32_t seed, const void *data, size_t size) {
    for (const uint8_t *p = data; size--; p++) seed = (seed ^ *p) * 16777619u;
    return seed;
}

static void path_for(char out[PATH], const char *name, const char *extension) {
    snprintf(out, PATH, "%s/.nightreader/%s.%s", hal_sd_root(), name, extension);
}

static bool read_file(const char *path, void *data, size_t size) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    header_t header;
    const bool ok = fread(&header, sizeof(header), 1, file) == 1 && header.magic == MAGIC &&
                    header.size == size && fread(data, size, 1, file) == 1 &&
                    header.check == hash(2166136261u, data, size);
    fclose(file);
    return ok;
}

// The new copy is complete before the old one goes, so losing power mid-save
// leaves at least one good file; load() looks at both.
static bool save(const char *name, const void *data, size_t size) {
    char path[PATH], temporary[PATH];
    snprintf(path, sizeof(path), "%s/.nightreader", hal_sd_root());
    mkdir(path, 0775);
    path_for(path, name, "dat");
    path_for(temporary, name, "tmp");
    FILE *file = fopen(temporary, "wb");
    if (!file) return false;
    const header_t header = {MAGIC, size, hash(2166136261u, data, size)};
    bool ok = fwrite(&header, sizeof(header), 1, file) == 1 && fwrite(data, size, 1, file) == 1;
    ok = fclose(file) == 0 && ok;
    if (!ok) return false;
    unlink(path);
    return rename(temporary, path) == 0;
}

static bool load(const char *name, void *data, size_t size) {
    char path[PATH];
    path_for(path, name, "dat");
    if (read_file(path, data, size)) return true;
    path_for(path, name, "tmp");
    if (read_file(path, data, size)) return true;
    memset(data, 0, size);
    return false;
}

void store_load_settings(settings_t *settings) {
    if (!load("settings", settings, sizeof(*settings)))
        *settings = (settings_t){.brightness = 6, .screen_off = 2};
}

bool store_save_settings(const settings_t *settings) { return save("settings", settings, sizeof(*settings)); }

static void name_book(char out[24], const char *name, uint32_t size) {
    snprintf(out, 24, "%08lx%08lx", (unsigned long)hash(2166136261u, name, strlen(name)), (unsigned long)size);
}

void store_select(const char *name, uint32_t size) { name_book(book_file, name, size); }
bool store_load_book(book_state_t *state) { return load(book_file, state, sizeof(*state)); }
bool store_save_book(const book_state_t *state) { return save(book_file, state, sizeof(*state)); }

int store_progress(const char *name, uint32_t size) {
    char id[24], path[PATH];
    name_book(id, name, size);
    path_for(path, id, "dat");
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    struct { header_t header; mark_t last; } head;
    const bool ok = fread(&head, sizeof(head), 1, file) == 1 && head.header.magic == MAGIC;
    fclose(file);
    return ok ? head.last.permille : -1;
}
