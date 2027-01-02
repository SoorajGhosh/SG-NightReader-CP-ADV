#include "gfx.h"
#include "font_latin.h"
#include "hal.h"
#include "utf8.h"
#include <stdio.h>
#include <string.h>

// JPF1 image: 32-byte header, sorted {u16 cp, u8 advance, u8 flags}, 12x12 bitmaps.
typedef struct { uint16_t cp; uint8_t advance, flags; } glyph_t;

static uint16_t *strip;
static int strip_y, strip_rows;
static int clip_left, clip_right = LCD_W;

static uint32_t header(unsigned offset) {
    uint32_t value;
    memcpy(&value, latin_fallback + offset, sizeof(value));
    return value;
}

static const glyph_t *glyphs(void) { return (const glyph_t *)(latin_fallback + header(16)); }

static unsigned find(uint32_t cp) {
    unsigned lo = 0, hi = header(12);
    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2;
        if (glyphs()[mid].cp < cp) lo = mid + 1;
        else hi = mid;
    }
    return lo < header(12) && glyphs()[lo].cp == cp ? lo : 0;   // 0 is the missing-glyph box
}

static int scaled(int n, unsigned percent) { return (n * (int)percent + 50) / 100; }

uint16_t gfx_rgb(unsigned r, unsigned g, unsigned b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }

void gfx_begin(uint16_t *pixels, int y, int rows, uint16_t background) {
    strip = pixels;
    strip_y = y;
    strip_rows = rows;
    for (int i = 0; i < LCD_W * rows; i++) strip[i] = background;
}

void gfx_fill(int x, int y, int w, int h, uint16_t color) {
    const int top = y > strip_y ? y : strip_y;
    const int bottom = y + h < strip_y + strip_rows ? y + h : strip_y + strip_rows;
    const int left = x > 0 ? x : 0, right = x + w < LCD_W ? x + w : LCD_W;
    for (int py = top; py < bottom; py++)
        for (int px = left; px < right; px++) strip[(py - strip_y) * LCD_W + px] = color;
}

void gfx_box(int x, int y, int w, int h, uint16_t color) {
    gfx_fill(x, y, w, 1, color);
    gfx_fill(x, y + h - 1, w, 1, color);
    gfx_fill(x, y, 1, h, color);
    gfx_fill(x + w - 1, y, 1, h, color);
}

void gfx_icon(int x, int y, icon_t icon, int scale, uint16_t color) {
    if (icon < 0 || y >= strip_y + strip_rows || y + 12 * scale <= strip_y) return;
    for (int row = 0; row < 12; row++)
        for (int col = 0; col < 12; col++)
            if (icons[icon][row] >> (11 - col) & 1) gfx_fill(x + col * scale, y + row * scale, scale, scale, color);
}

uint16_t gfx_dim(uint16_t p, unsigned percent) {
    return (p >> 11) * percent / 100 << 11 | (p >> 5 & 63) * percent / 100 << 5 | (p & 31) * percent / 100;
}

uint16_t gfx_mix(uint16_t a, uint16_t b, unsigned share) {
    const unsigned rest = 256 - share;
    return ((a >> 11) * rest + (b >> 11) * share) >> 8 << 11 |
           ((a >> 5 & 63) * rest + (b >> 5 & 63) * share) >> 8 << 5 | ((a & 31) * rest + (b & 31) * share) >> 8;
}

void gfx_image(int x, int y, int w, int h, const uint16_t *pixels) {
    for (int row = 0; row < h; row++) {
        const int py = y + row - strip_y;
        if (py >= 0 && py < strip_rows) memcpy(strip + py * LCD_W + x, pixels + row * w, w * sizeof(*pixels));
    }
}

unsigned gfx_advance(uint32_t cp, unsigned percent) { return scaled(glyphs()[find(cp)].advance, percent); }

int gfx_width(const char *s, size_t len, unsigned percent) {
    int width = 0;
    for (size_t i = 0, n; i < len; i += n) width += gfx_advance(utf8_decode(s, len, i, &n), percent);
    return width;
}

void gfx_clip(int left, int right) {
    clip_left = left;
    clip_right = right;
}

int gfx_text(int x, int y, const char *s, uint16_t color, unsigned percent) {
    const int size = scaled(FONT_CELL, percent);
    const size_t len = strlen(s);
    if (y >= strip_y + strip_rows || y + size <= strip_y) return x;
    const int top = y > strip_y ? y : strip_y;
    const int bottom = y + size < strip_y + strip_rows ? y + size : strip_y + strip_rows;
    for (size_t i = 0, n; i < len && x < clip_right; i += n) {
        const unsigned index = find(utf8_decode(s, len, i, &n));
        const uint8_t *bits = latin_fallback + header(20) + index * 2 * FONT_CELL;
        for (int py = top; py < bottom; py++) {
            const uint8_t *row = bits + 2 * ((py - y) * 100 / (int)percent);
            for (int px = 0; px < size && x + px < clip_right; px++) {
                const int column = px * 100 / (int)percent;
                if (x + px >= clip_left && row[column / 8] & (0x80 >> (column & 7)))
                    strip[(py - strip_y) * LCD_W + x + px] = color;
            }
        }
        x += scaled(glyphs()[index].advance, percent);
    }
    return x;
}

void gfx_ellipsis(char *out, size_t size, const char *s, int width, size_t tail) {
    const size_t len = strlen(s);
    if (gfx_width(s, len, 100) <= width) {
        snprintf(out, size, "%s", s);
        return;
    }
    size_t end = len > tail ? len - tail : 0;
    while (end < len && utf8_is_cont(s[end])) end++;
    const int room = width - gfx_width(s + end, len - end, 100) - (int)gfx_advance(0x2026, 100);
    size_t head = 0;
    for (size_t n; head < end; head += n) {
        utf8_decode(s, len, head, &n);
        if (gfx_width(s, head + n, 100) > room) break;
    }
    snprintf(out, size, "%.*s\xe2\x80\xa6%s", (int)head, s, s + end);
}
