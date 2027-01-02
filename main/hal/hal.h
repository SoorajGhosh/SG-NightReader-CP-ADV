#pragma once
// Everything the reader needs from the device. sim/ implements it for a PC.
#include <stdbool.h>
#include <stdint.h>

enum { LCD_W = 240, LCD_H = 135, STRIP_H = 27, BRIGHTNESS_LEVELS = 10, SOUND_RATE = 16000 };

typedef enum {
    KEY_NONE, KEY_ENTER, KEY_BACK, KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_TAB, KEY_DELETE, KEY_CHAR
} key_code_t;
typedef struct { key_code_t code; char ch; } hal_key_t;

// Lights the screen first, then reports each step through `status` as it starts.
// Returns NULL on success, else a message to show.
const char *hal_start(void (*status)(const char *step));     // not hal_init: the Wi-Fi library has one
const char *hal_version(void);
void hal_trace(const char *step);        // remembered across a crash, to name its cause
void hal_present(int y, int rows, const uint16_t *pixels);
void hal_backlight(unsigned level);      // 0 = off, 1..BRIGHTNESS_LEVELS
bool hal_key(hal_key_t *out);
// While typing, ; , . / are letters like any other (arrows with Fn) and Aa gives capitals.
void hal_typing(bool on);
// Plays 16-bit mono in the background, cutting off what still sounds. The samples stay in use until hal_sound_stop().
void hal_sound_play(const int16_t *samples, unsigned count);
void hal_sound_stop(void);
void hal_sound_volume(unsigned level);   // 1..10
int hal_battery(void);                   // percent, or -1 when unknown
bool hal_sd_mount(void);
void hal_sd_unmount(void);
const char *hal_sd_root(void);
int64_t hal_ms(void);
void hal_sleep(unsigned ms);
uint64_t hal_sd_free(void);              // bytes; slow the first time on a large card

// Wi-Fi. Either joins a network or makes one; scanning ends both. No memory is used while it is off.
typedef enum { WIFI_OFF, WIFI_JOINING, WIFI_READY, WIFI_FAILED } hal_wifi_t;
typedef struct { char name[33]; uint8_t strength; bool locked; } hal_network_t;     // strength: 1 to 3
unsigned hal_wifi_scan(hal_network_t *out, unsigned most);      // takes a few seconds; strongest first
bool hal_wifi_join(const char *name, const char *password);
bool hal_wifi_host(const char *name, const char *password);     // the password has 8 characters or more
hal_wifi_t hal_wifi_state(char address[16], unsigned *guests);  // guests: devices on the network it makes
void hal_wifi_off(void);
uint32_t hal_dice(void);                 // a random number, at its best once Wi-Fi has been on
