#pragma once
// Colours: a paper and an ink; the softer shades are mixed from them. A preset adds a background scene.
#include <stdbool.h>
#include <stdint.h>

typedef struct { const char *name; uint8_t rgb[3]; } swatch_t;
typedef struct { uint8_t paper, ink; } pair_t;
typedef enum { SCENE_NIGHT_HILLS, SCENE_MOON_LAKE, SCENE_CAT_WINDOW, SCENE_BOOKSHELF, SCENE_COUNT } scene_t;
// `key` names the preset in saved files and must stay as it is; `name` is what the reader sees.
typedef struct { const char *key, *name; pair_t pair; scene_t scene; uint8_t ramp[5][3]; } preset_t;
typedef struct { uint16_t paper, ink, muted, select; } colors_t;

enum { PAPER_COUNT = 7, INK_COUNT = 8, PRESET_COUNT = 6, THEME_CUSTOM = PRESET_COUNT };
extern const swatch_t papers[PAPER_COUNT], inks[INK_COUNT];
extern const preset_t presets[PRESET_COUNT];
extern const char *const scene_names[SCENE_COUNT];       // also in saved files: do not change

// `percent` darkens everything, for the brightness steps below the backlight's floor.
colors_t theme_colors(unsigned paper, unsigned ink, unsigned percent);
uint16_t theme_swatch(const swatch_t *swatch, unsigned percent);
bool theme_dark(unsigned paper);
bool theme_readable(unsigned paper, unsigned ink);
// The next ink that can be read on the paper; step 0 keeps `ink` if it can.
unsigned theme_next_ink(unsigned paper, unsigned ink, int step);
// The colour of a grey level in the preset's scene.
void theme_tint(const preset_t *preset, uint8_t grey, uint8_t rgb[3]);
