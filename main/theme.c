#include "theme.h"
#include "gfx.h"

const swatch_t papers[PAPER_COUNT] = {
    {"black", {0, 0, 0}}, {"violet", {14, 8, 24}}, {"blue", {8, 14, 28}}, {"green", {10, 22, 16}},
    {"grey", {26, 26, 30}}, {"paper", {242, 234, 213}}, {"white", {255, 255, 255}},
};
const swatch_t inks[INK_COUNT] = {
    {"amber", {200, 130, 50}}, {"violet", {196, 160, 255}}, {"blue", {150, 190, 225}}, {"green", {140, 190, 140}},
    {"grey", {170, 170, 170}}, {"red", {200, 50, 32}}, {"white", {228, 228, 228}}, {"ink", {37, 35, 31}},
};
// `ramp`: the scene's colours at grey 0, 51, 115, 191 and 255.
const preset_t presets[PRESET_COUNT] = {
    {"Kookie", "Kookie", {0, 0}, SCENE_NIGHT_HILLS, {{0, 0, 0}, {46, 20, 6}, {120, 62, 18}, {214, 140, 56}, {255, 184, 84}}},
    {"Pikuu", "Pikuu", {1, 1}, SCENE_MOON_LAKE, {{10, 5, 20}, {38, 22, 72}, {92, 58, 150}, {170, 126, 236}, {206, 166, 255}}},
    {"Blue", "Argo", {2, 2}, SCENE_MOON_LAKE, {{5, 10, 22}, {16, 36, 70}, {48, 88, 136}, {120, 170, 214}, {168, 214, 255}}},
    {"Grey", "Zen", {0, 4}, SCENE_CAT_WINDOW, {{0, 0, 0}, {32, 32, 35}, {84, 84, 88}, {160, 160, 164}, {236, 236, 240}}},
    {"Red", "Neo", {0, 5}, SCENE_MOON_LAKE, {{0, 0, 0}, {44, 8, 6}, {116, 24, 16}, {204, 58, 38}, {255, 104, 76}}},
    {"Paper", "Retro", {5, 7}, SCENE_NIGHT_HILLS, {{150, 124, 88}, {186, 160, 120}, {214, 194, 156}, {234, 222, 194}, {250, 245, 232}}},
};
const char *const scene_names[SCENE_COUNT] = {"Night hills", "Moon lake", "Cat window", "Bookshelf"};

static unsigned luma(const uint8_t rgb[3]) { return (rgb[0] * 77 + rgb[1] * 150 + rgb[2] * 29) >> 8; }

static uint16_t mix(const uint8_t paper[3], const uint8_t ink[3], unsigned share, unsigned percent) {
    unsigned out[3];
    for (int i = 0; i < 3; i++) out[i] = (paper[i] * (100 - share) + ink[i] * share) / 100 * percent / 100;
    return gfx_rgb(out[0], out[1], out[2]);
}

colors_t theme_colors(unsigned paper, unsigned ink, unsigned percent) {
    const uint8_t *p = papers[paper].rgb, *i = inks[ink].rgb;
    return (colors_t){mix(p, i, 0, percent), mix(p, i, 100, percent), mix(p, i, 66, percent), mix(p, i, 24, percent)};
}

uint16_t theme_swatch(const swatch_t *swatch, unsigned percent) { return mix(swatch->rgb, swatch->rgb, 0, percent); }

bool theme_dark(unsigned paper) { return luma(papers[paper].rgb) < 128; }

bool theme_readable(unsigned paper, unsigned ink) {
    const int distance = (int)luma(papers[paper].rgb) - (int)luma(inks[ink].rgb);
    return distance > 100 || distance < -50;
}

unsigned theme_next_ink(unsigned paper, unsigned ink, int step) {
    for (unsigned tries = 0; tries < INK_COUNT; tries++) {
        ink = (ink + step + INK_COUNT) % INK_COUNT;
        if (theme_readable(paper, ink)) return ink;
        if (!step) step = 1;
    }
    return ink;
}

void theme_tint(const preset_t *preset, uint8_t grey, uint8_t rgb[3]) {
    static const uint8_t stops[] = {0, 51, 115, 191, 255};
    unsigned at = 0;
    while (at < 3 && grey > stops[at + 1]) at++;
    const int span = stops[at + 1] - stops[at], part = grey - stops[at];
    for (int i = 0; i < 3; i++) rgb[i] = (preset->ramp[at][i] * (span - part) + preset->ramp[at + 1][i] * part) / span;
}
