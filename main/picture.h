#pragma once
// The background picture: 240 x 135 pixels in a .raw file on the card, read back
// strip by strip, so it costs no memory and no decoding.
#include "gfx.h"
#include "theme.h"
#include <stdbool.h>

// Which one picture_draw() uses. A preset's file is made the first time it is needed.
bool picture_use_preset(unsigned preset);
void picture_use_own(const char *name);         // empty = none
void picture_close(void);
bool picture_ready(void);
// Mixes `strength` percent of the picture into a freshly cleared strip.
void picture_draw(uint16_t *strip, int y, int rows, unsigned strength);

// The user's own pictures: /.nightreader/pictures/<name>.raw
void picture_folder(char *out, size_t size);
bool picture_add(const char *path, const char *name);       // slow; false if the file cannot be used
void picture_remove(const char *name);

// Small copies; the caller frees them.
uint16_t *picture_small(const char *name, int w, int h);    // one of the user's own
uint16_t *picture_look(const char *path, int w, int h);     // any .jpg or .png; slow
uint8_t *picture_scene(scene_t scene, int w, int h);        // grey, for theme_tint()
