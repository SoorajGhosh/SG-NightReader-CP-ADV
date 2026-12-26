#pragma once
// Text and boxes, drawn one horizontal strip of the screen at a time.
#include <stddef.h>
#include <stdint.h>

enum { FONT_CELL = 12 };

void gfx_begin(uint16_t *pixels, int y, int rows, uint16_t background);
void gfx_fill(int x, int y, int w, int h, uint16_t color);
void gfx_image(int x, int y, int w, int h, const uint16_t *pixels);
// `percent` scales the 6x12 face. Returns the pen position after the text.
int gfx_text(int x, int y, const char *s, uint16_t color, unsigned percent);
unsigned gfx_advance(uint32_t cp, unsigned percent);
int gfx_width(const char *s, size_t len, unsigned percent);
// Shorten to `width` pixels, keeping the end of the text ("Some long ti~Vol. 12").
void gfx_ellipsis(char *out, size_t size, const char *s, int width, size_t tail);
uint16_t gfx_rgb(unsigned r, unsigned g, unsigned b);
