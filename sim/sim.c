// Runs the real UI against a folder on a PC. Reads a key script from argv:
// arrows U D L R, E=Enter, X=Esc, T=Tab, B=Del, S=screenshot, W=let timers pass, others typed.
// With SERVE=1 it runs on afterwards: the page for adding books is on http://localhost:8080 with code 123456.
// Made-up Wi-Fi: "Home" wants "password", "Cafe" is open, the third never answers.
#include "hal.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static uint16_t screen[LCD_H][LCD_W];
static const char *script, *root, *shots;
static unsigned shot, level = 99;
static int64_t skipped;

const char *hal_start(void (*status)(const char *)) { (void)status; return NULL; }
const char *hal_version(void) { return VERSION; }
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

uint64_t hal_sd_free(void) { return getenv("FULL") ? 1 << 20 : 7ull << 30; }

static hal_wifi_t wifi;
unsigned hal_wifi_scan(hal_network_t *out, unsigned most) {
    static const hal_network_t found[] = {{"Home", 3, true}, {"Cafe", 2, false}, {"Neighbour with a long name 5 GHz", 1, true}};
    for (unsigned i = 0; i < 3 && i < most; i++) out[i] = found[i];
    return getenv("NO_WIFI") ? 0 : 3;
}
bool hal_wifi_join(const char *name, const char *password) {
    wifi = !strcmp(name, "Cafe") || (!strcmp(name, "Home") && !strcmp(password, "password")) ? WIFI_READY : WIFI_FAILED;
    printf("join %s %s\n", name, password);
    return true;
}
bool hal_wifi_host(const char *name, const char *password) {
    printf("host %s %s\n", name, password);
    wifi = WIFI_READY;
    return true;
}
hal_wifi_t hal_wifi_state(char address[16], unsigned *guests) {
    strcpy(address, "192.168.178.123");
    *guests = getenv("GUEST") != NULL;
    return wifi;
}
void hal_wifi_off(void) { wifi = WIFI_OFF; }
uint32_t hal_dice(void) { return 123456; }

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
    while (getenv("SERVE")) {
        ui_step();
        usleep(5000);
    }
    return 0;
}
