// Stand-in board for the emulator: SD card is a flash volume, keys come from a script,
// and each step prints a screen checksum with free heap and stack.
#include "hal.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <string.h>
#ifndef KEYS
// First start, covers, a book in three themes, a built-in picture on a theme, a .wav from the books folder as the
// key sound, and the book again with that sound in memory.
#define KEYS "EEWWWWWWRRRRERRcRcRRTDDDDRXRXXXXWRRREWRRERWEDDDDDWEWREWDREWWXXLLDWEDEDDEWEDDEWEWXXXWUEWRRRcRRRcRXWWW"
#endif
static const char *keys = KEYS;
static uint32_t crc;
const char *hal_start(void (*status)(const char *)) { status("x"); return NULL; }
const char *hal_version(void) { return "emulator"; }
void hal_trace(const char *s) { printf("TRACE %s\n", s); }
void hal_present(int y, int rows, const uint16_t *p) { if (!y) crc = 0; for (int i = 0; i < rows * LCD_W; i++) crc = crc * 31 + p[i]; }
void hal_typing(bool on) { (void)on; }
void hal_sound_play(const int16_t *samples, unsigned count) { printf("SOUND %u samples, last %d\n", count, samples[count - 1]); }
void hal_sound_stop(void) {}
void hal_sound_volume(unsigned level) { (void)level; }
void hal_backlight(unsigned l) { printf("LIGHT %u\n", l); }
int hal_battery(void) { return 50; }
bool hal_key(hal_key_t *o) {
    static int64_t last; static bool done;
    if (hal_ms() - last < 700) return false;
    last = hal_ms();
    printf("screen %08lx heap free %u min %u largest %u stack left %u\n", (unsigned long)crc, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), (unsigned)uxTaskGetStackHighWaterMark(NULL));
    if (!*keys) { if (!done) puts("SCRIPT DONE"); done = true; return false; }
    const char c = *keys++; if (c == 'W') return false;     // W: wait, for covers
    static const char codes[] = "?EXLRUDTB"; const char *k = strchr(codes, c);
    printf("KEY %c\n", c); *o = k ? (hal_key_t){k - codes, 0} : (hal_key_t){KEY_CHAR, c}; return true;
}
bool hal_sd_mount(void) {
    static wl_handle_t wl = WL_INVALID_HANDLE; if (wl != WL_INVALID_HANDLE) return true;
    const esp_vfs_fat_mount_config_t c = {.max_files = 4};
    esp_err_t e = esp_vfs_fat_spiflash_mount_rw_wl("/sdcard", "storage", &c, &wl); printf("MOUNT %s\n", esp_err_to_name(e)); return e == ESP_OK;
}
void hal_sd_unmount(void) {}
const char *hal_sd_root(void) { return "/sdcard"; }
int64_t hal_ms(void) { return esp_timer_get_time() / 1000; }
void hal_sleep(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms) ? pdMS_TO_TICKS(ms) : 1); }
uint64_t hal_sd_free(void) {
    uint64_t total = 0, left = 0;
    esp_vfs_fat_info("/sdcard", &total, &left);
    return left;
}
