#pragma once
// Text and boxes, drawn one horizontal strip of the screen at a time.
#include "icons.h"
#include <stddef.h>
#include <stdint.h>

enum { FONT_CELL = 12 };

void gfx_begin(uint16_t *pixels, int y, int rows, uint16_t background);
void gfx_fill(int x, int y, int w, int h, uint16_t color);
void gfx_box(int x, int y, int w, int h, uint16_t color);
void gfx_icon(int x, int y, icon_t icon, int scale, uint16_t color);
void gfx_image(int x, int y, int w, int h, const uint16_t *pixels);
// Text shows only between these columns, until gfx_clip(0, LCD_W).
void gfx_clip(int left, int right);
// `percent` scales the 6x12 face. Returns the pen position after the text.
int gfx_text(int x, int y, const char *s, uint16_t color, unsigned percent);
unsigned gfx_advance(uint32_t cp, unsigned percent);
int gfx_width(const char *s, size_t len, unsigned percent);
// Shorten to `width` pixels, keeping the end of the text ("Some long ti~Vol. 12").
void gfx_ellipsis(char *out, size_t size, const char *s, int width, size_t tail);
uint16_t gfx_rgb(unsigned r, unsigned g, unsigned b);
// `percent` of the colour's own brightness.
uint16_t gfx_dim(uint16_t color, unsigned percent);
// `share` of 256 parts of `b`, the rest of `a`.
uint16_t gfx_mix(uint16_t a, uint16_t b, unsigned share);
