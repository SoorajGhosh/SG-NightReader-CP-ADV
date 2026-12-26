#include "covers.h"
#include "book.h"
#include "store.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { TILE_BYTES = TILE_W * TILE_H * 2, COVER_BYTES = COVER_W * COVER_H * 2 };

static void cover_path(char out[PATH_CAP_MAX], const char *name, uint32_t size) {
    char id[24], file[40];
    store_book_id(id, name, size);
    snprintf(file, sizeof(file), "covers/%s.raw", id);
    store_path(out, file);
}

cover_state_t cover_state(const char *name, uint32_t size) {
    char path[PATH_CAP_MAX];
    struct stat info;
    cover_path(path, name, size);
    if (stat(path, &info)) return COVER_MISSING;
    return info.st_size == TILE_BYTES + COVER_BYTES ? COVER_READY : COVER_NONE;
}

uint16_t *cover_load(const char *name, uint32_t size, bool large) {
    char path[PATH_CAP_MAX];
    cover_path(path, name, size);
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    const size_t bytes = large ? COVER_BYTES : TILE_BYTES;
    uint16_t *pixels = malloc(bytes);
    const bool ok = pixels && !fseek(file, large ? TILE_BYTES : 0, SEEK_SET) && fread(pixels, bytes, 1, file) == 1;
    fclose(file);
    if (ok) return pixels;
    free(pixels);
    return NULL;
}

static uint16_t average(const uint16_t *p) {        // of a 2 x 2 block
    const uint16_t four[] = {p[0], p[1], p[COVER_W], p[COVER_W + 1]};
    unsigned r = 0, g = 0, b = 0;
    for (int i = 0; i < 4; i++) r += four[i] >> 11, g += four[i] >> 5 & 63, b += four[i] & 31;
    return r / 4 << 11 | g / 4 << 5 | b / 4;
}

void cover_make(const char *name, uint32_t size) {
    char path[PATH_CAP_MAX];
    store_path(path, "");
    path[strlen(path) - 1] = 0;             // without the last slash
    mkdir(path, 0775);
    store_path(path, "covers");
    mkdir(path, 0775);
    cover_path(path, name, size);
    // An empty file first: a picture that crashes the decoder is not tried twice.
    FILE *file = fopen(path, "wb");
    if (!file) return;
    fclose(file);
    uint16_t *large = book_cover(COVER_W, COVER_H), *tile = large ? malloc(TILE_BYTES) : NULL;
    if (tile && (file = fopen(path, "wb"))) {
        for (int y = 0; y < TILE_H; y++)
            for (int x = 0; x < TILE_W; x++) tile[y * TILE_W + x] = average(&large[2 * y * COVER_W + 2 * x]);
        fwrite(tile, TILE_BYTES, 1, file);
        fwrite(large, COVER_BYTES, 1, file);
        fclose(file);
    }
    free(tile);
    free(large);
}
