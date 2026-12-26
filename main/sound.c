#include "sound.h"
#include "hal.h"
#include "sounds.h"
#include "store.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { LONGEST = SOUND_RATE, FADE = SOUND_RATE / 50, SILENCE = 200 };

const char *const builtin_sounds[BUILTIN_SOUNDS] = {"*Droplet", "*Ting"};
static const struct { const int16_t *samples; unsigned count; } builtin[BUILTIN_SOUNDS] = {
    {sound_droplet, sizeof(sound_droplet) / 2}, {sound_ting, sizeof(sound_ting) / 2}};

static struct { const int16_t *samples; unsigned count; int16_t *own; } now;

static void own_path(char out[PATH_CAP_MAX], const char *name) {
    char file[SOUND_NAME + 16];
    snprintf(file, sizeof(file), "sounds/%s.raw", name);
    store_path(out, file);
}

static bool load(const char *name) {
    char path[PATH_CAP_MAX];
    struct stat info;
    own_path(path, name);
    if (stat(path, &info) || info.st_size < 2 || info.st_size > LONGEST * 2) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    now.own = malloc(info.st_size);
    const bool ok = now.own && fread(now.own, info.st_size, 1, file) == 1;
    fclose(file);
    now.samples = now.own;
    now.count = info.st_size / 2;
    return ok;
}

void sound_use(const char *name) {
    hal_sound_stop();
    free(now.own);
    memset(&now, 0, sizeof(now));
    if (!name[0]) return;
    unsigned which = 0;
    if (name[0] != '*') {
        if (load(name)) return;
        free(now.own);
        now.own = NULL;
    } else for (unsigned i = 0; i < BUILTIN_SOUNDS; i++) if (!strcmp(name, builtin_sounds[i])) which = i;
    now.samples = builtin[which].samples;
    now.count = builtin[which].count;
}

void sound_play(void) { if (now.count) hal_sound_play(now.samples, now.count); }

// ---- The user's own ----------------------------------------------------------

typedef struct { FILE *file; unsigned channels, bytes, rate; uint32_t frames; } wav_t;

static uint32_t little(const uint8_t *p, unsigned bytes) {
    uint32_t value = 0;
    while (bytes--) value = value << 8 | p[bytes];
    return value;
}

// Leaves the file at the first sample.
static bool wav_open(wav_t *wav, FILE *file) {
    uint8_t head[24];
    *wav = (wav_t){.file = file};
    if (fread(head, 12, 1, file) != 1 || memcmp(head, "RIFF", 4) || memcmp(head + 8, "WAVE", 4)) return false;
    for (int guard = 0; guard < 50 && fread(head, 8, 1, file) == 1; guard++) {
        const uint32_t size = little(head + 4, 4);
        if (!memcmp(head, "data", 4)) {
            if (wav->channels) wav->frames = size / (wav->channels * wav->bytes);
            return wav->frames > 0;
        }
        uint32_t skip = size;
        if (!memcmp(head, "fmt ", 4)) {
            if (size < 16 || fread(head, 16, 1, file) != 1) return false;
            const unsigned format = little(head, 2), bits = little(head + 14, 2);
            wav->channels = little(head + 2, 2);
            wav->rate = little(head + 4, 4);
            wav->bytes = bits / 8;
            if ((format != 1 && format != 0xfffe) || bits % 8 || !wav->bytes || wav->bytes > 4 || !wav->channels ||
                wav->channels > 8 || wav->rate < 4000 || wav->rate > 192000) return false;
            skip -= 16;
        }
        if (skip > INT32_MAX - 1 || fseek(file, skip + (size & 1), SEEK_CUR)) return false;
    }
    return false;
}

// One frame, its channels mixed.
static bool wav_next(wav_t *wav, int *out) {
    uint8_t frame[8 * 4];
    if (!wav->frames || fread(frame, wav->channels * wav->bytes, 1, wav->file) != 1) return false;
    wav->frames--;
    int sum = 0;
    for (unsigned c = 0; c < wav->channels; c++) {
        if (wav->bytes == 1) sum += (frame[c] - 128) * 256;
        else sum += (int16_t)little(frame + (c + 1) * wav->bytes - 2, 2);       // the two highest bytes
    }
    *out = sum / (int)wav->channels;
    return true;
}

// To SOUND_RATE: averages when there are more samples than needed, draws a line between them when there are fewer.
static unsigned convert(wav_t *wav, int16_t *out) {
    int before, after;
    if (!wav_next(wav, &before)) return 0;
    after = before;
    unsigned count = 0;
    uint32_t phase = 0;                 // from `before` to `after`, in parts of SOUND_RATE
    for (bool more = true; more && count < LONGEST;) {
        int64_t sum = 0;
        unsigned read = 0;
        for (phase += wav->rate; more && phase >= SOUND_RATE; phase -= SOUND_RATE) {
            before = after;
            more = wav_next(wav, &after);
            sum += after;
            read++;
        }
        const int value = wav->rate > SOUND_RATE && read ? (int)(sum / read)
                        : before + (int)((int64_t)(after - before) * (phase % SOUND_RATE) / SOUND_RATE);
        if (more && (count || abs(value) > SILENCE)) out[count++] = value;      // a late start feels slow
    }
    for (unsigned i = 0; i < FADE && i < count; i++) out[count - 1 - i] = out[count - 1 - i] * (int)i / FADE;
    return count;
}

void sound_folder(char *out, size_t size) {
    char path[PATH_CAP_MAX];
    store_path(path, "sounds");
    snprintf(out, size, "%s", path);
}

bool sound_add(const char *path, const char *name) {
    char out[PATH_CAP_MAX];
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    wav_t wav;
    int16_t *samples = wav_open(&wav, file) ? malloc(LONGEST * 2) : NULL;
    const unsigned count = samples ? convert(&wav, samples) : 0;
    fclose(file);
    bool ok = false;
    if (count) {
        store_path(out, "");
        out[strlen(out) - 1] = 0;               // without the last slash
        mkdir(out, 0775);
        sound_folder(out, sizeof(out));
        mkdir(out, 0775);
        own_path(out, name);
        file = fopen(out, "wb");
        ok = file && fwrite(samples, count * 2, 1, file) == 1;
        if (file) ok = fclose(file) == 0 && ok;
        if (!ok) unlink(out);
    }
    free(samples);
    return ok;
}

void sound_remove(const char *name) {
    char path[PATH_CAP_MAX];
    own_path(path, name);
    unlink(path);
}
