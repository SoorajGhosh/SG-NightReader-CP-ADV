// Themes: the presets, where the picture shows, and the user's own colours. Pictures are in ui_pictures.c.
#include "picture.h"
#include "screens.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool custom(void) { return ui.settings.theme >= PRESET_COUNT; }

// ---- Small pictures of a theme -----------------------------------------------

typedef struct {
    const preset_t *preset;             // colours `grey`; without it `color` is used
    const uint8_t *grey;
    const uint16_t *color;              // both may be NULL
    int w, h;
} small_t;

// Home in a few boxes. `label` replaces the line for the book. Nothing is drawn outside w x h.
static void draw_mini(int x, int y, int w, int h, const small_t *from, unsigned strength, unsigned percent,
                      const char *label, const colors_t *t) {
    if (y >= ui.strip_y + STRIP_H || y + h <= ui.strip_y) return;
    gfx_fill(x, y, w, h, t->paper);
    for (int row = 0; row < h && (from->grey || from->color); row++) {
        if (y + row < ui.strip_y || y + row >= ui.strip_y + STRIP_H) continue;
        uint16_t line[LCD_W];
        for (int col = 0; col < w; col++) {
            const int at = row * from->h / h * from->w + col * from->w / w;
            uint8_t rgb[3];
            uint16_t pixel;
            if (from->preset) {
                theme_tint(from->preset, from->grey[at], rgb);
                pixel = gfx_rgb(rgb[0], rgb[1], rgb[2]);
            } else pixel = from->color[at];
            line[col] = gfx_mix(t->paper, gfx_dim(pixel, percent), strength * 256 / 100);
        }
        gfx_image(x, y + row, w, 1, line);
    }
    if (label) gfx_text(x + 6, y + 3, label, t->muted, 100);
    else {
        gfx_fill(x + w / 20, y + h / 6, w * 9 / 10, 2, t->select);
        gfx_fill(x + w / 20, y + h / 6, w * 9 / 20, 2, t->ink);
    }
    const int step = w * 9 / 40;
    for (int i = 0; i < 4; i++) {
        const int left = x + w / 20 + i * step, top = y + h * 3 / 8, height = h * 2 / 5;
        if (i == 1) gfx_fill(left, top, step - 2, height, t->select);
        gfx_box(left, top, step - 2, height, i == 1 ? t->ink : t->muted);
        gfx_fill(left + step / 2 - 3, top + height / 2 - 2, 4, 4, t->ink);
    }
}

// ---- Theme -------------------------------------------------------------------

static const struct { const char *name, *note; uint8_t on; } places[] = {
    {"App", "menus", PICTURE_APP}, {"Page", "while reading", PICTURE_PAGE},
    {"Both", "menus and pages", PICTURE_APP | PICTURE_PAGE}, {"None", "", 0}};

static const screen_t presets_screen, place_screen, custom_screen, colors_screen;
static unsigned theme_cursor;

static unsigned place_now(void) {
    unsigned i = 0;
    while (i < COUNT(places) - 1 && places[i].on != ui.settings.picture_on) i++;
    return i;
}

static void theme_draw(const colors_t *c) {
    static const char *const notes[] = {"Choose a ready-made theme", "Where the picture is shown", "Make your own theme"};
    draw_header("Theme", NULL, c);
    gfx_text(LIST_LEFT, 20, notes[theme_cursor], c->muted, 100);
    const struct { icon_t icon; const char *label, *value; } items[] = {
        {ICON_PRESETS, "Presets", custom() ? "Off" : presets[ui.settings.theme].name},
        {ICON_PICTURE, "Picture", places[place_now()].name}, {ICON_CUSTOM, "Custom", custom() ? "On" : "Off"}};
    for (unsigned i = 0; i < COUNT(items); i++)
        draw_button(6 + i * 77, 36, 74, 78, items[i].icon, 3, items[i].label, items[i].value, i == theme_cursor, c);
    draw_hint("Left/Right  Enter open  Esc back", c);
}

static void theme_key(hal_key_t key) {
    static const screen_t *const screens[] = {&presets_screen, &place_screen, &custom_screen};
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_ENTER) return ui_open(screens[theme_cursor]);
    theme_cursor = moved_in_grid(theme_cursor, COUNT(screens), COUNT(screens), key.code);
}

// ---- Presets -----------------------------------------------------------------

enum { CARD_W = 96, CARD_H = 54, SIDE_W = 56, SIDE_H = 32, SCENES = SCENE_COUNT };
static struct { unsigned cursor; uint8_t *scenes[SCENES]; } carousel;

static void presets_show(void) {
    carousel.cursor = custom() ? 0 : ui.settings.theme;
    for (unsigned i = 0; i < SCENES; i++) carousel.scenes[i] = picture_scene(i, CARD_W, CARD_H);
}

static void presets_hide(void) {
    for (unsigned i = 0; i < SCENES; i++) {
        free(carousel.scenes[i]);
        carousel.scenes[i] = NULL;
    }
}

static void draw_card(int x, int y, int w, int h, unsigned preset, unsigned percent) {
    const preset_t *p = &presets[preset];
    percent = percent * ui_pixel_percent() / 100;
    const colors_t t = theme_colors(p->pair.paper, p->pair.ink, percent);
    draw_mini(x, y, w, h, &(small_t){p, carousel.scenes[p->scene], NULL, CARD_W, CARD_H}, 60, percent, NULL, &t);
}

static void presets_draw(const colors_t *c) {
    char text[40];
    theme_draw(c);
    const corner_t at = draw_window("Presets", 232, 116, c);
    draw_card(at.x + 8, at.y + 32, SIDE_W, SIDE_H, (carousel.cursor + PRESET_COUNT - 1) % PRESET_COUNT, 55);
    draw_card(at.x + 168, at.y + 32, SIDE_W, SIDE_H, (carousel.cursor + 1) % PRESET_COUNT, 55);
    draw_card(at.x + 68, at.y + 20, CARD_W, CARD_H, carousel.cursor, 100);
    gfx_box(at.x + 66, at.y + 18, CARD_W + 4, CARD_H + 4, c->ink);
    snprintf(text, sizeof(text), "<  %s  >%s", presets[carousel.cursor].name, carousel.cursor == ui.settings.theme ? "  now" : "");
    draw_middle(LCD_W / 2, at.y + 78, text, c->ink);
    for (int i = 0; i < PRESET_COUNT; i++)
        gfx_fill(LCD_W / 2 - PRESET_COUNT * 4 + 2 + i * 8, at.y + 93, 4, 4, i == (int)carousel.cursor ? c->ink : c->select);
    draw_middle(LCD_W / 2, at.y + 101, "Left/Right  Enter use  Esc cancel", c->muted);
}

static void presets_key(hal_key_t key) {
    carousel.cursor = (carousel.cursor + PRESET_COUNT + key_step(key)) % PRESET_COUNT;
    ui.dirty = true;
    if (key.code == KEY_ENTER) {
        ui.settings.theme = carousel.cursor;
        ui_theme_changed();
    }
    if (key.code == KEY_ENTER || key.code == KEY_BACK) ui_back();
}

// ---- Where the picture shows -------------------------------------------------

enum { STRENGTH = COUNT(places), WHICH, PLACE_ROWS };       // the rows below the places
static unsigned place_cursor;

static void place_show(void) { if (place_cursor != WHICH) place_cursor = place_now(); }

static void picture_value(char out[40]) {
    const settings_t *s = &ui.settings;
    const char *name = custom() ? s->picture : s->theme_picture[s->theme];
    char title[PICTURE_NAME];
    picture_title(title, name[0] ? name : custom() ? "None" : "Default");
    gfx_ellipsis(out, 36, title, 96, 4);
    strcat(out, " >");
}

static void place_draw(const colors_t *c) {
    static const char *const hints[] = {"Enter use  Esc cancel", "Left/Right  Enter keep", "Enter choose  Esc back"};
    const char *hint = hints[place_cursor < STRENGTH ? 0 : place_cursor - STRENGTH + 1];
    char value[40];
    theme_draw(c);
    const corner_t at = draw_window("Show the picture on", 176, 126, c);
    for (unsigned i = 0; i < PLACE_ROWS; i++) {
        const int y = at.y + 19 + i * 14 + (i >= STRENGTH ? 6 : 0);
        if (i == place_cursor) gfx_fill(at.x + 2, y - 1, 172, 14, c->select);
        if (i >= STRENGTH) {
            if (i == STRENGTH) snprintf(value, sizeof(value), "< %u%% >", ui.settings.picture_strength);
            else picture_value(value);
            gfx_text(at.x + 10, y, i == STRENGTH ? "Strength" : "Picture", c->ink, 100);
            draw_right(at.x + 166, y, value, c->ink);
            continue;
        }
        gfx_text(at.x + 10, y, places[i].name, c->ink, 100);
        gfx_text(at.x + 46, y, places[i].note, c->muted, 100);
        if (i == place_now()) draw_right(at.x + 166, y, "now", c->muted);
    }
    gfx_fill(at.x + 10, at.y + 76, 156, 1, c->select);
    draw_middle(LCD_W / 2, at.y + 111, hint, c->muted);
}

static void place_key(hal_key_t key) {
    if (key.code == KEY_UP || key.code == KEY_DOWN) place_cursor = moved_cursor(place_cursor, PLACE_ROWS, key.code, 1);
    if (place_cursor == WHICH && (key.code == KEY_ENTER || key.code == KEY_RIGHT)) return gallery_open(ui.settings.theme);
    if (place_cursor == STRENGTH && key_step(key)) {
        const int next = ui.settings.picture_strength + 10 * key_step(key);
        if (next >= 10 && next <= 100) ui.settings.picture_strength = next;
        ui_settings_changed();
    }
    if (key.code == KEY_ENTER && place_cursor < STRENGTH) {
        ui.settings.picture_on = places[place_cursor].on;
        ui_theme_changed();
    }
    if (key.code != KEY_ENTER && key.code != KEY_BACK) return;
    place_cursor = 0;                   // only the gallery comes back to its row
    ui_back();
}

// ---- Custom ------------------------------------------------------------------

enum { CUSTOM_PAGE, CUSTOM_APP, CUSTOM_PICTURE, CUSTOM_ROWS, LOOK_W = 90, LOOK_H = 46 };
static struct { unsigned cursor; uint16_t *picture; } own;

static void custom_hide(void) {
    free(own.picture);
    own.picture = NULL;
}

static void custom_show(void) {
    custom_hide();
    if (ui.settings.picture[0]) own.picture = picture_small(ui.settings.picture, LOOK_W, LOOK_H);
}

static void pair_name(char out[32], unsigned paper, unsigned ink) {
    snprintf(out, 32, "%s on %s >", inks[ink].name, papers[paper].name);
    out[0] = toupper((unsigned char)out[0]);
}

static void custom_draw(const colors_t *c) {
    static const char *const labels[CUSTOM_ROWS] = {"Page colour", "App colour", "Picture"};
    const settings_t *s = &ui.settings;
    const unsigned percent = ui_pixel_percent();
    char value[40], title[PICTURE_NAME];
    draw_header("Custom theme", custom() ? "In use" : "Not in use", c);
    for (unsigned i = 0; i < CUSTOM_ROWS; i++) {
        if (i == CUSTOM_PAGE) pair_name(value, s->page_paper, s->page_ink);
        if (i == CUSTOM_APP) pair_name(value, s->app_paper, s->app_ink);
        if (i == CUSTOM_PICTURE) {
            picture_title(title, s->picture[0] ? s->picture : "None");
            gfx_ellipsis(value, 32, title, 130, 6);
            strcat(value, " >");
        }
        draw_row(i, i == own.cursor, ICON_NONE, labels[i], value, c);
    }
    const colors_t app = theme_colors(s->app_paper, s->app_ink, percent), page = theme_colors(s->page_paper, s->page_ink, percent);
    const small_t with = {.color = own.picture, .w = LOOK_W, .h = LOOK_H}, without = {0};
    draw_mini(22, 69, LOOK_W, LOOK_H, s->picture_on & PICTURE_APP ? &with : &without, s->picture_strength, percent, "App", &app);
    gfx_box(21, 68, LOOK_W + 2, LOOK_H + 2, c->muted);
    gfx_fill(127, 69, LOOK_W, LOOK_H, page.paper);
    for (int row = 0; own.picture && s->picture_on & PICTURE_PAGE && row < LOOK_H; row++) {
        uint16_t line[LOOK_W];
        for (int col = 0; col < LOOK_W; col++)
            line[col] = gfx_mix(page.paper, gfx_dim(own.picture[row * LOOK_W + col], percent), s->picture_strength * 128 / 100);
        gfx_image(127, 69 + row, LOOK_W, 1, line);
    }
    gfx_box(126, 68, LOOK_W + 2, LOOK_H + 2, c->muted);
    gfx_text(131, 72, "Page", page.muted, 100);
    gfx_text(131, 85, "The moon rose", page.ink, 100);
    gfx_text(131, 98, "over the hills", page.ink, 100);
    draw_hint("Up/Down  Enter change  Esc back", c);
}

static void colors_open(bool page);

static void custom_key(hal_key_t key) {
    if (key.code == KEY_BACK) return ui_back();
    if (key.code != KEY_ENTER) own.cursor = moved_cursor(own.cursor, CUSTOM_ROWS, key.code, 1);
    else if (own.cursor == CUSTOM_PICTURE) gallery_open(THEME_CUSTOM);
    else colors_open(own.cursor == CUSTOM_PAGE);
}

// ---- A pair of colours -------------------------------------------------------

static struct { bool page, on_text; pair_t pair; } mix;

static void colors_open(bool page) {
    const settings_t *s = &ui.settings;
    mix.page = page;
    mix.on_text = false;
    mix.pair = page ? (pair_t){s->page_paper, s->page_ink} : (pair_t){s->app_paper, s->app_ink};
    ui_open(&colors_screen);
}

static void draw_swatches(int x, int y, const swatch_t *swatches, unsigned count, unsigned chosen, const colors_t *c) {
    for (unsigned i = 0; i < count; i++, x += 17) {
        gfx_fill(x, y, 14, 10, theme_swatch(&swatches[i], ui_pixel_percent()));
        gfx_box(x - 1, y - 1, 16, 12, c->muted);
        if (i == chosen) gfx_box(x - 3, y - 3, 20, 16, c->ink);
    }
}

static void colors_draw(const colors_t *c) {
    custom_draw(c);
    const corner_t at = draw_window(mix.page ? "Page colour" : "App colour", 216, 112, c);
    gfx_fill(at.x + 2, at.y + 18 + 18 * mix.on_text, 212, 17, c->select);
    gfx_text(at.x + 8, at.y + 21, "Background", c->ink, 100);
    draw_swatches(at.x + 76, at.y + 22, papers, PAPER_COUNT, mix.pair.paper, c);
    gfx_text(at.x + 8, at.y + 39, "Text", c->ink, 100);
    draw_swatches(at.x + 76, at.y + 40, inks, INK_COUNT, mix.pair.ink, c);
    const colors_t t = theme_colors(mix.pair.paper, mix.pair.ink, ui_pixel_percent());
    gfx_box(at.x + 9, at.y + 58, 198, 36, c->muted);
    gfx_fill(at.x + 10, at.y + 59, 196, 34, t.paper);
    gfx_text(at.x + 16, at.y + 63, "The moon rose slowly over the", t.ink, 100);
    gfx_text(at.x + 16, at.y + 77, "quiet hills.", t.ink, 100);
    draw_middle(LCD_W / 2, at.y + 97, "Arrows choose  Enter use", c->muted);
}

static void colors_key(hal_key_t key) {
    settings_t *s = &ui.settings;
    const int step = key_step(key);
    ui.dirty = true;
    if (key.code == KEY_UP || key.code == KEY_DOWN) mix.on_text = key.code == KEY_DOWN;
    if (step && mix.on_text) mix.pair.ink = theme_next_ink(mix.pair.paper, mix.pair.ink, step);
    else if (step) {
        // A paper on which the ink vanishes brings a readable one along.
        mix.pair.paper = (mix.pair.paper + PAPER_COUNT + step) % PAPER_COUNT;
        if (!theme_readable(mix.pair.paper, mix.pair.ink)) mix.pair.ink = theme_dark(mix.pair.paper) ? 0 : INK_COUNT - 1;
    }
    if (key.code == KEY_ENTER) {
        *(mix.page ? &s->page_paper : &s->app_paper) = mix.pair.paper;
        *(mix.page ? &s->page_ink : &s->app_ink) = mix.pair.ink;
        s->theme = THEME_CUSTOM;
        ui_theme_changed();
    }
    if (key.code == KEY_ENTER || key.code == KEY_BACK) ui_back();
}

const screen_t theme_screen = {.draw = theme_draw, .key = theme_key};
static const screen_t presets_screen = {.show = presets_show, .hide = presets_hide, .draw = presets_draw, .key = presets_key};
static const screen_t place_screen = {.show = place_show, .draw = place_draw, .key = place_key};
static const screen_t custom_screen = {.show = custom_show, .hide = custom_hide, .draw = custom_draw, .key = custom_key};
static const screen_t colors_screen = {.show = custom_show, .hide = custom_hide, .draw = colors_draw, .key = colors_key};
