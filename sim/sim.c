// Runs the real UI against a folder on a PC. Reads a key script from argv:
// arrows U D L R, E=Enter, X=Esc, T=Tab, B=Del, S=screenshot, W=let timers pass, others typed.
#include "hal.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint16_t screen[LCD_H][LCD_W];
static const char *script, *root, *shots;
static unsigned shot, level = 99;
static int64_t skipped;

const char *hal_init(void (*status)(const char *)) { (void)status; return NULL; }
const char *hal_version(void) { return "1.1.1"; }
void hal_trace(const char *step) { (void)step; }
void hal_present(int y, int rows, const uint16_t *pixels) { memcpy(screen[y], pixels, rows * LCD_W * 2); }
void hal_sound_play(const int16_t *samples, unsigned count) {
    long loud = 0;                              // reads them all, so a bad pointer shows
    for (unsigned i = 0; i < count; i++) loud += abs(samples[i]);
    if (getenv("SOUNDS")) printf("sound %u samples, average %ld\n", count, loud / count);
}
void hal_sound_stop(void) {}
void hal_sound_volume(unsigned l) { if (getenv("SOUNDS")) printf("volume %u\n", l); }
void hal_typing(bool on) { (void)on; }
void hal_backlight(unsigned l) { if (l != level) printf("backlight %u\n", level = l); }
int hal_battery(void) { return 82; }
bool hal_sd_mount(void) { return !getenv("NO_SD"); }
void hal_sd_unmount(void) {}
const char *hal_sd_root(void) { return root; }
void hal_sleep(unsigned ms) { (void)ms; }
int64_t hal_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return 100000 + skipped + t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

bool hal_key(hal_key_t *out) {
    static bool settle;
    if ((settle = !settle)) return false;       // draw between keys
    const char c = *script;
    if (!c) return false;
    script++;
    static const char codes[] = "?EXLRUDTB";
    const char *known = strchr(codes, c);
    if (c == 'S') {
        char path[256];
        snprintf(path, sizeof(path), "%s/%02u.raw", shots, shot++);
        FILE *f = fopen(path, "wb");
        fwrite(screen, sizeof(screen), 1, f);
        fclose(f);
        return false;
    }
    if (c == 'W') { skipped += 4000; return false; }
    if (c == 'Z') { skipped += 3600000; return false; }
    *out = known ? (hal_key_t){known - codes, 0} : (hal_key_t){KEY_CHAR, c};
    return true;
}

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    root = argv[1];
    shots = argv[2];
    script = argv[3];
    ui_start();
    while (*script) ui_step();
    for (int i = 0; i < 4; i++) ui_step();
    return 0;
}
