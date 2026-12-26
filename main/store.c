#include "store.h"
#include "hal.h"
#include "theme.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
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

// ---- Text files --------------------------------------------------------------

void store_path(char out[PATH_CAP_MAX], const char *name) {
    snprintf(out, PATH_CAP_MAX, "%s/.nightreader/%s", hal_sd_root(), name);
}

static void text_paths(char path[PATH], char temporary[PATH], const char *name) {
    path_for(path, name, "txt");
    path_for(temporary, name, "new");
}

static FILE *open_complete(const char *path) {
    FILE *file = fopen(path, "rb");
    char tail[4];
    if (file && !fseek(file, -4, SEEK_END) && fread(tail, 4, 1, file) == 1 && !memcmp(tail, "end\n", 4)) {
        rewind(file);
        return file;
    }
    if (file) fclose(file);
    return NULL;
}

FILE *store_read_text(const char *name) {
    char path[PATH], temporary[PATH];
    text_paths(path, temporary, name);
    FILE *file = open_complete(path);
    return file ? file : open_complete(temporary);
}

FILE *store_write_text(const char *name) {
    char path[PATH], temporary[PATH];
    snprintf(path, sizeof(path), "%s/.nightreader", hal_sd_root());
    mkdir(path, 0775);
    text_paths(path, temporary, name);
    return fopen(temporary, "wb");
}

bool store_commit_text(FILE *file, const char *name) {
    char path[PATH], temporary[PATH];
    text_paths(path, temporary, name);
    bool ok = fputs("end\n", file) >= 0 && !ferror(file);
    ok = fclose(file) == 0 && ok;
    if (!ok) return false;
    unlink(path);
    return rename(temporary, path) == 0;
}

bool store_line(FILE *file, char *line, size_t size) {
    if (!fgets(line, size, file)) return false;
    line[strcspn(line, "\r\n")] = 0;
    return strcmp(line, "end") != 0;
}

// ---- Settings ----------------------------------------------------------------

typedef struct { const char *name; size_t offset; uint8_t low, high; } number_t;
#define NUMBER(field, low, high) {#field, offsetof(settings_t, field), low, high}
static const number_t numbers[] = {
    NUMBER(brightness, 1, BRIGHTNESS_LEVELS), NUMBER(text_size, 0, 3), NUMBER(screen_off, 0, 4),
    NUMBER(grid, 0, 1), NUMBER(picture_on, 0, 3), NUMBER(picture_strength, 10, 100),
    NUMBER(sound_on, 0, 3), NUMBER(sound_volume, 1, VOLUMES),
};
typedef struct { const char *name; size_t offset; const swatch_t *choices; unsigned count; } color_t;
static const color_t color_fields[] = {
    {"page_background", offsetof(settings_t, page_paper), papers, PAPER_COUNT},
    {"page_text", offsetof(settings_t, page_ink), inks, INK_COUNT},
    {"app_background", offsetof(settings_t, app_paper), papers, PAPER_COUNT},
    {"app_text", offsetof(settings_t, app_ink), inks, INK_COUNT},
};
typedef struct { const char *name; size_t offset, size; } text_t;
#define TEXT(field) {#field, offsetof(settings_t, field), sizeof(((settings_t *)0)->field)}
static const text_t texts[] = {TEXT(books), TEXT(last), TEXT(picture), TEXT(sound)};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

void store_defaults(settings_t *settings) {
    *settings = (settings_t){.brightness = 6, .screen_off = 2, .grid = true, .picture_on = PICTURE_APP, .picture_strength = 40,
                             .sound_on = SOUND_APP, .sound_volume = 5};
    strcpy(settings->sound, builtin_sounds[0]);
}

int store_category(const settings_t *settings, const char *name) {
    for (unsigned i = 0; i < settings->categories; i++)
        if (!strcasecmp(settings->category[i], name)) return i;     // FAT ignores case
    return -1;
}

static void parse_setting(settings_t *settings, const char *name, const char *value) {
    uint8_t *base = (uint8_t *)settings;
    for (unsigned i = 0; i < COUNT(numbers); i++)
        if (!strcmp(name, numbers[i].name)) {
            const int n = atoi(value);
            if (n >= numbers[i].low && n <= numbers[i].high) base[numbers[i].offset] = n;
        }
    for (unsigned i = 0; i < COUNT(color_fields); i++)
        for (unsigned c = 0; !strcmp(name, color_fields[i].name) && c < color_fields[i].count; c++)
            if (!strcmp(value, color_fields[i].choices[c].name)) base[color_fields[i].offset] = c;
    for (unsigned i = 0; i < COUNT(texts); i++)
        if (!strcmp(name, texts[i].name)) snprintf((char *)base + texts[i].offset, texts[i].size, "%s", value);
    if (!strcmp(name, "theme")) {
        settings->theme = THEME_CUSTOM;
        for (unsigned i = 0; i < PRESET_COUNT; i++) if (!strcmp(value, presets[i].key)) settings->theme = i;
    }
    for (unsigned i = 0; i < PRESET_COUNT; i++)
        if (!strncmp(name, "picture_", 8) && !strcmp(name + 8, presets[i].key))
            snprintf(settings->theme_picture[i], PICTURE_NAME, "%s", value);
    if (!strcmp(name, "category") && *value && strlen(value) < FOLDER_NAME &&
        settings->categories < MAX_CATEGORIES && store_category(settings, value) < 0)
        strcpy(settings->category[settings->categories++], value);
}

// Version 1.0.0 kept a binary settings.dat.
static void import_old_settings(settings_t *settings) {
    struct { uint8_t brightness, theme, text_size, screen_off; char last_path[320], last_title[96]; } old;
    if (!load("settings", &old, sizeof(old))) return;
    static const uint8_t preset_of[] = {0, 3, 4, 5};        // Amber, Grey, Red, Paper
    settings->theme = preset_of[old.theme & 3];
    if (old.brightness && old.brightness <= BRIGHTNESS_LEVELS) settings->brightness = old.brightness;
    if (old.text_size < 4) settings->text_size = old.text_size;
    if (old.screen_off < 5) settings->screen_off = old.screen_off;
    old.last_path[sizeof(old.last_path) - 1] = 0;
    const size_t root = strlen(hal_sd_root());
    if (!strncmp(old.last_path, hal_sd_root(), root)) strcpy(settings->last, old.last_path + root);
}

// 1.0.1 had no themes, only two colour pairs and one picture.
static void import_themeless(settings_t *settings, unsigned picture_mode) {
    settings->theme = THEME_CUSTOM;
    if (settings->picture[0]) {
        char from[PATH_CAP_MAX], to[PATH_CAP_MAX], name[128];
        static const uint8_t shown_on[] = {0, PICTURE_APP, PICTURE_APP, PICTURE_APP | PICTURE_PAGE};
        settings->picture_on = shown_on[picture_mode & 3];
        store_path(to, "pictures");
        mkdir(to, 0775);
        snprintf(name, sizeof(name), "pictures/%s.raw", settings->picture);
        store_path(from, "picture.raw");
        store_path(to, name);
        rename(from, to);
        return;
    }
    if (settings->page_paper != settings->app_paper || settings->page_ink != settings->app_ink) return;
    for (unsigned i = 0; i < PRESET_COUNT; i++)
        if (presets[i].pair.paper == settings->app_paper && presets[i].pair.ink == settings->app_ink) settings->theme = i;
}

void store_load_settings(settings_t *settings) {
    store_defaults(settings);
    FILE *file = store_read_text("settings");
    if (!file) {
        import_old_settings(settings);
        return;
    }
    char line[PATH_CAP_MAX + 24];
    bool themed = false;
    unsigned picture_mode = 0;
    while (store_line(file, line, sizeof(line))) {
        char *value = strchr(line, '=');
        if (!value) continue;
        *value++ = 0;
        parse_setting(settings, line, value);
        if (!strcmp(line, "theme")) themed = true;
        if (!strcmp(line, "picture_mode")) picture_mode = atoi(value);
    }
    fclose(file);
    settings->page_ink = theme_next_ink(settings->page_paper, settings->page_ink, 0);
    settings->app_ink = theme_next_ink(settings->app_paper, settings->app_ink, 0);
    if (!themed) import_themeless(settings, picture_mode);
}

bool store_save_settings(const settings_t *settings) {
    FILE *file = store_write_text("settings");
    if (!file) return false;
    const uint8_t *base = (const uint8_t *)settings;
    for (unsigned i = 0; i < COUNT(numbers); i++) fprintf(file, "%s=%u\n", numbers[i].name, base[numbers[i].offset]);
    fprintf(file, "theme=%s\n", settings->theme < PRESET_COUNT ? presets[settings->theme].key : "custom");
    for (unsigned i = 0; i < PRESET_COUNT; i++)
        if (settings->theme_picture[i][0]) fprintf(file, "picture_%s=%s\n", presets[i].key, settings->theme_picture[i]);
    for (unsigned i = 0; i < COUNT(color_fields); i++)
        fprintf(file, "%s=%s\n", color_fields[i].name, color_fields[i].choices[base[color_fields[i].offset]].name);
    for (unsigned i = 0; i < COUNT(texts); i++) fprintf(file, "%s=%s\n", texts[i].name, (const char *)base + texts[i].offset);
    for (unsigned i = 0; i < settings->categories; i++) fprintf(file, "category=%s\n", settings->category[i]);
    return store_commit_text(file, "settings");
}

// ---- Books -------------------------------------------------------------------

void store_book_id(char out[24], const char *name, uint32_t size) {
    snprintf(out, 24, "%08lx%08lx", (unsigned long)hash(2166136261u, name, strlen(name)), (unsigned long)size);
}

void store_select(const char *name, uint32_t size) { store_book_id(book_file, name, size); }
bool store_load_book(book_state_t *state) { return load(book_file, state, sizeof(*state)); }
bool store_save_book(const book_state_t *state) { return save(book_file, state, sizeof(*state)); }

int store_progress(const char *name, uint32_t size) {
    char id[24], path[PATH];
    store_book_id(id, name, size);
    path_for(path, id, "dat");
    FILE *file = fopen(path, "rb");
    if (!file) return -1;
    struct { header_t header; mark_t last; } head;
    const bool ok = fread(&head, sizeof(head), 1, file) == 1 && head.header.magic == MAGIC;
    fclose(file);
    return ok ? head.last.permille : -1;
}
