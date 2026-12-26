#include "picture.h"
#include "epub_raster.h"
#include "hal.h"
#include "scenes.h"
#include "store.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { RAW_BYTES = LCD_W * LCD_H * 2 };

static char shown[PATH_CAP_MAX];        // the .raw file in use, empty for none
static FILE *ready;                     // kept open while the picture is shown

// ---- Decoding ----------------------------------------------------------------

typedef struct { FILE *file; } source_t;
typedef struct { const uint8_t *data; size_t left; } memory_t;
typedef struct { uint16_t *color; uint8_t *grey; int w, h; const pjpg_info *info; } canvas_t;     // one of the two

static size_t read_source(void *context, uint8_t *out, size_t size) {
    FILE *file = ((source_t *)context)->file;
    if (out) return fread(out, 1, size, file);
    return fseek(file, size, SEEK_CUR) ? 0 : size;      // the decoders skip this way
}

static size_t read_memory(void *context, uint8_t *out, size_t size) {
    memory_t *memory = context;
    if (size > memory->left) size = memory->left;
    if (out) memcpy(out, memory->data, size);
    memory->data += size;
    memory->left -= size;
    return size;
}

// Fills the canvas: the longer side is cropped equally at both ends.
static int fill_tile(void *context, unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *rgb) {
    const canvas_t *canvas = context;
    const unsigned sw = canvas->info->preview_width, sh = canvas->info->preview_height;
    if (!sw || !sh) return 0;
    const bool wide = sw * canvas->h > sh * canvas->w;
    const int tw = wide ? (sw * canvas->h + sh - 1) / sh : canvas->w, th = wide ? canvas->h : (sh * canvas->w + sw - 1) / sw;
    const int ox = (tw - canvas->w) / 2, oy = (th - canvas->h) / 2;
    for (unsigned row = 0; row < h; row++) {
        const int top = (int)((y + row) * th / sh) - oy, bottom = (int)((y + row + 1) * th / sh) - oy;
        for (unsigned col = 0; col < w; col++) {
            const uint8_t *p = rgb + 3 * (row * w + col);
            const int left = (int)((x + col) * tw / sw) - ox, right = (int)((x + col + 1) * tw / sw) - ox;
            for (int ty = top < 0 ? 0 : top; ty < bottom && ty < canvas->h; ty++)
                for (int tx = left < 0 ? 0 : left; tx < right && tx < canvas->w; tx++) {
                    if (canvas->grey) canvas->grey[ty * canvas->w + tx] = p[1];
                    else canvas->color[ty * canvas->w + tx] = gfx_rgb(p[0], p[1], p[2]);
                }
        }
    }
    return 1;
}

// The size in a JPEG's frame header, to choose how far to shrink while decoding.
static bool jpeg_size(FILE *file, unsigned *w, unsigned *h) {
    fseek(file, 2, SEEK_SET);
    for (int guard = 0; guard < 200; guard++) {
        uint8_t head[4], frame[5];
        if (fread(head, 4, 1, file) != 1 || head[0] != 0xff) return false;
        const unsigned length = head[2] << 8 | head[3];
        if (head[1] >= 0xc0 && head[1] <= 0xc2) {
            if (fread(frame, 5, 1, file) != 1) return false;
            *h = frame[1] << 8 | frame[2];
            *w = frame[3] << 8 | frame[4];
            return *w && *h;
        }
        if (length < 2 || fseek(file, length - 2, SEEK_CUR)) return false;
    }
    return false;
}

static pjpg_status decode(FILE *file, canvas_t *canvas, pjpg_info *info) {
    source_t source = {file};
    const pjpg_crop full = {0, 0, UINT16_MAX, UINT16_MAX};      // without it, PNGs shrink to 160 x 120
    uint8_t magic[2] = {0};
    if (fread(magic, 2, 1, file) != 1) return PJPG_INVALID;
    if (magic[0] == 0x89) {
        rewind(file);
        return epub_png_decode(read_source, &source, &full, fill_tile, canvas, info, NULL);
    }
    unsigned w, h, shift = 0;
    if (!jpeg_size(file, &w, &h)) return PJPG_INVALID;
    while (shift < 3 && w >> (shift + 1) >= LCD_W && h >> (shift + 1) >= LCD_H) shift++;
    rewind(file);
    pjpg_status status = pjpg_dc_preview(read_source, &source, fill_tile, canvas, info);
    if (status != PJPG_UNSUPPORTED) return status;
    rewind(file);
    status = epub_baseline_reduced(read_source, &source, &full, shift, fill_tile, canvas, info, NULL);
    if (status != PJPG_UNSUPPORTED) return status;
    rewind(file);
    return epub_gray_baseline(read_source, &source, shift < 2 ? &full : NULL, fill_tile, canvas, info, NULL);
}

uint16_t *picture_look(const char *path, int w, int h) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    pjpg_info info = {0};
    canvas_t canvas = {.color = calloc(w * h, sizeof(uint16_t)), .w = w, .h = h, .info = &info};
    const bool ok = canvas.color && decode(file, &canvas, &info) == PJPG_OK;
    fclose(file);
    if (ok) return canvas.color;
    free(canvas.color);
    return NULL;
}

uint8_t *picture_scene(scene_t scene, int w, int h) {
    static const memory_t scenes[] = {
        [SCENE_NIGHT_HILLS] = {scene_night_hills, sizeof(scene_night_hills)},
        [SCENE_MOON_LAKE] = {scene_moon_lake, sizeof(scene_moon_lake)},
        [SCENE_CAT_WINDOW] = {scene_cat_window, sizeof(scene_cat_window)},
        [SCENE_BOOKSHELF] = {scene_bookshelf, sizeof(scene_bookshelf)}};
    const pjpg_crop full = {0, 0, UINT16_MAX, UINT16_MAX};
    memory_t source = scenes[scene];
    pjpg_info info = {0};
    canvas_t canvas = {.grey = calloc(w * h, 1), .w = w, .h = h, .info = &info};
    if (canvas.grey && epub_gray_baseline(read_memory, &source, &full, fill_tile, &canvas, &info, NULL) == PJPG_OK)
        return canvas.grey;
    free(canvas.grey);
    return NULL;
}

// ---- Names -------------------------------------------------------------------

void picture_scene_name(char out[PICTURE_NAME], unsigned preset, scene_t scene) {
    snprintf(out, PICTURE_NAME, "*%s %s", presets[preset].key, scene_names[scene]);
}

bool picture_is_scene(const char *name, unsigned *preset, scene_t *scene) {
    char known[PICTURE_NAME];
    for (unsigned i = 0; name[0] == '*' && i < PRESET_COUNT * SCENE_COUNT; i++) {
        *preset = i / SCENE_COUNT;
        *scene = i % SCENE_COUNT;
        picture_scene_name(known, *preset, *scene);
        if (!strcmp(name, known)) return true;
    }
    return false;
}

void picture_title(char out[PICTURE_NAME], const char *name) {
    unsigned preset;
    scene_t scene;
    if (picture_is_scene(name, &preset, &scene)) snprintf(out, PICTURE_NAME, "%s, %s", scene_names[scene], presets[preset].name);
    else snprintf(out, PICTURE_NAME, "%s", name);
}

// ---- Files on the card -------------------------------------------------------

void picture_folder(char *out, size_t size) {
    char path[PATH_CAP_MAX];
    store_path(path, "pictures");
    snprintf(out, size, "%s", path);
}

static void own_path(char out[PATH_CAP_MAX], const char *name) {
    char file[128];
    snprintf(file, sizeof(file), "pictures/%s.raw", name);
    store_path(out, file);
}

static bool complete(const char *path) {
    struct stat info;
    return !stat(path, &info) && info.st_size == RAW_BYTES;
}

static FILE *create(const char *path) {
    char folder[PATH_CAP_MAX];
    store_path(folder, "pictures");
    folder[strlen(folder) - strlen("/pictures")] = 0;
    mkdir(folder, 0775);
    picture_folder(folder, sizeof(folder));
    mkdir(folder, 0775);
    return fopen(path, "wb");
}

static bool finish(FILE *file, const char *path, bool ok) {
    ok = fclose(file) == 0 && ok;
    if (!ok) unlink(path);
    return ok;
}

bool picture_add(const char *path, const char *name) {
    char out[PATH_CAP_MAX];
    own_path(out, name);
    picture_close();
    uint16_t *pixels = picture_look(path, LCD_W, LCD_H);
    FILE *file = pixels ? create(out) : NULL;
    const bool ok = file && finish(file, out, fwrite(pixels, RAW_BYTES, 1, file) == 1);
    free(pixels);
    return ok;
}

void picture_remove(const char *name) {
    char path[PATH_CAP_MAX];
    own_path(path, name);
    picture_close();
    unlink(path);
}

static uint16_t *scene_small(unsigned preset, scene_t scene, int w, int h) {
    uint8_t *grey = picture_scene(scene, w, h), rgb[3];
    uint16_t *small = grey ? malloc(w * h * sizeof(*small)) : NULL;
    for (int i = 0; small && i < w * h; i++) {
        theme_tint(&presets[preset], grey[i], rgb);
        small[i] = gfx_rgb(rgb[0], rgb[1], rgb[2]);
    }
    free(grey);
    return small;
}

uint16_t *picture_small(const char *name, int w, int h) {
    char path[PATH_CAP_MAX];
    unsigned preset;
    scene_t scene;
    if (picture_is_scene(name, &preset, &scene)) return scene_small(preset, scene, w, h);
    own_path(path, name);
    FILE *file = complete(path) ? fopen(path, "rb") : NULL;
    if (!file) return NULL;
    uint16_t line[LCD_W], *small = malloc(w * h * sizeof(*small));
    for (int row = 0; small && row < h; row++) {
        if (fseek(file, (long)(row * LCD_H / h) * LCD_W * 2, SEEK_SET) || fread(line, sizeof(line), 1, file) != 1)
            memset(line, 0, sizeof(line));
        for (int col = 0; col < w; col++) small[row * w + col] = line[col * LCD_W / w];
    }
    fclose(file);
    return small;
}

static unsigned dithered(unsigned value, unsigned levels, unsigned threshold) {
    const unsigned exact = value * (levels - 1) * 16 / 255 + threshold;
    return exact / 16 >= levels ? levels - 1 : exact / 16;
}

// The screen has 32 or 64 steps per colour, too few for a dark sky: mix neighbours.
static bool scene_make(const preset_t *preset, scene_t scene, const char *path) {
    static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    uint8_t *grey = picture_scene(scene, LCD_W, LCD_H);
    FILE *file = grey ? create(path) : NULL;
    bool ok = file != NULL;
    for (int y = 0; ok && y < LCD_H; y++) {
        uint16_t line[LCD_W];
        for (int x = 0; x < LCD_W; x++) {
            uint8_t rgb[3];
            const unsigned t = bayer[y & 3][x & 3];
            theme_tint(preset, grey[y * LCD_W + x], rgb);
            line[x] = dithered(rgb[0], 32, t) << 11 | dithered(rgb[1], 64, t) << 5 | dithered(rgb[2], 32, t);
        }
        ok = fwrite(line, sizeof(line), 1, file) == 1;
    }
    free(grey);
    return file && finish(file, path, ok);
}

// ---- Showing -----------------------------------------------------------------

bool picture_use(const char *name) {
    char file[64];
    unsigned preset;
    scene_t scene;
    picture_close();
    shown[0] = 0;
    if (!name[0]) return false;
    if (!picture_is_scene(name, &preset, &scene)) own_path(shown, name);
    else {
        const preset_t *p = &presets[preset];
        // A new look needs a new number. A preset's own scene has kept its short name since 1.1.0.
        if (scene == p->scene) snprintf(file, sizeof(file), "theme1-%s.raw", p->key);
        else snprintf(file, sizeof(file), "theme1-%s-%s.raw", p->key, scene_names[scene]);
        store_path(shown, file);
        if (!complete(shown)) scene_make(p, scene, shown);
    }
    if (!complete(shown)) shown[0] = 0;
    return shown[0] != 0;
}

void picture_close(void) {
    if (ready) fclose(ready);
    ready = NULL;
}

bool picture_ready(void) { return shown[0] != 0; }

void picture_draw(uint16_t *strip, int y, int rows, unsigned strength) {
    if (!ready && shown[0]) ready = fopen(shown, "rb");
    if (!ready) return;
    uint16_t line[LCD_W];
    fseek(ready, (long)y * LCD_W * 2, SEEK_SET);
    strength = strength * 256 / 100;
    for (int row = 0; row < rows && fread(line, sizeof(line), 1, ready) == 1; row++)
        for (int x = 0; x < LCD_W; x++) strip[row * LCD_W + x] = gfx_mix(strip[row * LCD_W + x], line[x], strength);
}
