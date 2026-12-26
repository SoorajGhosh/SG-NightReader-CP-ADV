#pragma once
// The background picture: 240 x 135 pixels in a .raw file on the card, read back
// strip by strip, so it costs no memory and no decoding.
#include "gfx.h"
#include "theme.h"
#include <stdbool.h>

// A picture is known by its name: "*Blue Moon lake" is a built-in scene in a preset's colours,
// anything else is the user's own, and empty is none. No file name can start with '*'.
enum { PICTURE_NAME = 96 };
void picture_scene_name(char out[PICTURE_NAME], unsigned preset, scene_t scene);
bool picture_is_scene(const char *name, unsigned *preset, scene_t *scene);
void picture_title(char out[PICTURE_NAME], const char *name);       // as the user should see it

// Which one picture_draw() uses; false if there is none. A scene's file is made the first time it is needed.
bool picture_use(const char *name);
void picture_close(void);
bool picture_ready(void);
// Mixes `strength` percent of the picture into a freshly cleared strip.
void picture_draw(uint16_t *strip, int y, int rows, unsigned strength);

// The user's own pictures: /.nightreader/pictures/<name>.raw
void picture_folder(char *out, size_t size);
bool picture_add(const char *path, const char *name);       // slow; false if the file cannot be used
void picture_remove(const char *name);

// Small copies; the caller frees them.
uint16_t *picture_small(const char *name, int w, int h);
uint16_t *picture_look(const char *path, int w, int h);     // any .jpg or .png; slow
uint8_t *picture_scene(scene_t scene, int w, int h);        // grey, for theme_tint()
