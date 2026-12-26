// Themes: the presets, where the picture shows, and the user's own colours and pictures.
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

static const screen_t presets_screen, place_screen, custom_screen, colors_screen, gallery_screen, files_screen;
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

enum { CARD_W = 96, CARD_H = 54, SIDE_W = 56, SIDE_H = 32, SCENES = SCENE_CAT_WINDOW + 1 };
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

static unsigned place_cursor;

static void place_show(void) { place_cursor = place_now(); }

static void place_draw(const colors_t *c) {
    char value[16];
    theme_draw(c);
    const corner_t at = draw_window("Show the picture on", 176, 112, c);
    for (unsigned i = 0; i <= COUNT(places); i++) {
        const int y = at.y + 19 + i * 14 + (i == COUNT(places) ? 6 : 0);
        if (i == place_cursor) gfx_fill(at.x + 2, y - 1, 172, 14, c->select);
        if (i == COUNT(places)) {
            snprintf(value, sizeof(value), "< %u%% >", ui.settings.picture_strength);
            gfx_text(at.x + 10, y, "Strength", c->ink, 100);
            draw_right(at.x + 166, y, value, c->ink);
            continue;
        }
        gfx_text(at.x + 10, y, places[i].name, c->ink, 100);
        gfx_text(at.x + 46, y, places[i].note, c->muted, 100);
        if (i == place_now()) draw_right(at.x + 166, y, "now", c->muted);
    }
    gfx_fill(at.x + 10, at.y + 76, 156, 1, c->select);
    draw_middle(LCD_W / 2, at.y + 97, place_cursor == COUNT(places) ? "Left/Right  Enter keep" : "Enter use  Esc cancel", c->muted);
}

static void place_key(hal_key_t key) {
    if (key.code == KEY_UP || key.code == KEY_DOWN) place_cursor = moved_cursor(place_cursor, COUNT(places) + 1, key.code, 1);
    if (place_cursor == COUNT(places) && key_step(key)) {
        const int next = ui.settings.picture_strength + 10 * key_step(key);
        if (next >= 10 && next <= 100) ui.settings.picture_strength = next;
        ui_settings_changed();
    }
    if (key.code == KEY_ENTER && place_cursor < COUNT(places)) {
        ui.settings.picture_on = places[place_cursor].on;
        ui_theme_changed();
    }
    if (key.code == KEY_ENTER || key.code == KEY_BACK) ui_back();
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
    char value[40];
    draw_header("Custom theme", custom() ? "In use" : "Not in use", c);
    for (unsigned i = 0; i < CUSTOM_ROWS; i++) {
        if (i == CUSTOM_PAGE) pair_name(value, s->page_paper, s->page_ink);
        if (i == CUSTOM_APP) pair_name(value, s->app_paper, s->app_ink);
        if (i == CUSTOM_PICTURE) {
            gfx_ellipsis(value, 32, s->picture[0] ? s->picture : "None", 130, 6);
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
    else if (own.cursor == CUSTOM_PICTURE) ui_open(&gallery_screen);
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

// ---- My pictures -------------------------------------------------------------

enum { SHOWN = 6, COLUMNS = 3, FIRST_PICTURE = 2, THUMB_W = 60, THUMB_H = 34 };    // after Add and None
static struct {
    unsigned cursor, first;
    uint16_t *thumbs[SHOWN];
    bool loaded;
    char added[sizeof(ui.settings.picture)];        // to select on coming back
} gallery;

static unsigned gallery_count(void) { return library_count() + FIRST_PICTURE; }

// "cat.jpg.raw" -> "cat.jpg"
static void gallery_name(char out[128], unsigned item) {
    snprintf(out, 128, "%s", library_entry(item - FIRST_PICTURE)->name);
    out[strlen(out) - strlen(".raw")] = 0;
}

static void drop_thumbs(void) {
    for (unsigned i = 0; i < SHOWN; i++) {
        free(gallery.thumbs[i]);
        gallery.thumbs[i] = NULL;
    }
    gallery.loaded = false;
}

static void gallery_show(void) {
    char path[PATH_CAP_MAX], name[128];
    drop_thumbs();
    picture_folder(path, sizeof(path));
    library_open(path, LIST_RAW, NULL);
    const char *wanted = gallery.added[0] ? gallery.added : ui.settings.picture;
    if (gallery.cursor >= gallery_count()) gallery.cursor = 0;
    for (unsigned i = FIRST_PICTURE; i < gallery_count(); i++) {
        gallery_name(name, i);
        if (!strcmp(name, wanted)) gallery.cursor = i;
    }
    gallery.added[0] = 0;
}

static void gallery_hide(void) {
    drop_thumbs();
    library_close();
}

static void gallery_prepare(void) {
    const unsigned first = gallery.cursor / SHOWN * SHOWN;
    if (gallery.loaded && gallery.first == first) return;
    drop_thumbs();
    for (unsigned i = first < FIRST_PICTURE ? FIRST_PICTURE : first; i < first + SHOWN && i < gallery_count(); i++) {
        char name[128];
        gallery_name(name, i);
        gallery.thumbs[i - first] = picture_small(name, THUMB_W, THUMB_H);
    }
    gallery.first = first;
    gallery.loaded = true;
}

static void draw_pixels(int x, int y, int w, int h, const uint16_t *pixels) {
    for (int row = 0; row < h; row++) {
        if (y + row < ui.strip_y || y + row >= ui.strip_y + STRIP_H) continue;
        uint16_t line[LCD_W];
        for (int col = 0; col < w; col++) line[col] = gfx_dim(pixels[row * w + col], ui_pixel_percent());
        gfx_image(x, y + row, w, 1, line);
    }
}

static void gallery_draw(const colors_t *c) {
    char right[16];
    snprintf(right, sizeof(right), "%u", library_count());
    draw_header("My pictures", right, c);
    for (unsigned i = gallery.first; i < gallery.first + SHOWN && i < gallery_count(); i++) {
        const int at = i - gallery.first, x = 6 + at % COLUMNS * 77, y = 17 + at / COLUMNS * 52;
        const bool selected = i == gallery.cursor;
        char name[128], label[40];
        if (i < FIRST_PICTURE) strcpy(name, i ? "None" : "Add");
        else gallery_name(name, i);
        gfx_ellipsis(label, sizeof(label), name, 66, 4);
        if (selected) gfx_fill(x, y, 74, 51, c->select);
        gfx_box(x, y, 74, 51, selected ? c->ink : c->select);
        if (!i) gfx_icon(x + 25, y + 8, ICON_ADD, 2, c->ink);
        else if (gallery.thumbs[at]) draw_pixels(x + 7, y + 3, THUMB_W, THUMB_H, gallery.thumbs[at]);
        else gfx_box(x + 7, y + 3, THUMB_W, THUMB_H, c->muted);
        draw_middle(x + 37, y + 38, label, selected ? c->ink : c->muted);
        if (custom() && i && !strcmp(i < FIRST_PICTURE ? "" : name, ui.settings.picture)) gfx_fill(x + 3, y + 3, 3, THUMB_H, c->ink);
    }
    draw_hint(gallery.cursor < FIRST_PICTURE ? "Enter select  Esc back" : "Enter use  Del remove  Esc back", c);
}

static void remove_picture(unsigned item) {
    if (item != 1) return;
    char name[128];
    gallery_name(name, gallery.cursor);
    picture_remove(name);
    if (!strcmp(name, ui.settings.picture)) ui.settings.picture[0] = 0;
    ui_theme_changed();
    gallery_show();
    ui_toast("Removed");
}

static void files_open(void);

static void gallery_key(hal_key_t key) {
    static const char *const sure[] = {"Cancel", "Remove"};
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_DELETE && gallery.cursor >= FIRST_PICTURE)
        return popup_open("Remove this picture?", "Your own file stays on", "the card.", sure, 2, remove_picture);
    if (key.code != KEY_ENTER) {
        gallery.cursor = moved_in_grid(gallery.cursor, gallery_count(), COLUMNS, key.code);
        return;
    }
    if (!gallery.cursor) return files_open();
    settings_t *s = &ui.settings;
    char name[128] = "";
    if (gallery.cursor >= FIRST_PICTURE) gallery_name(name, gallery.cursor);
    if (strlen(name) >= sizeof(s->picture)) return ui_toast("Its file name is too long");
    strcpy(s->picture, name);
    s->theme = THEME_CUSTOM;
    if (name[0] && !s->picture_on) s->picture_on = PICTURE_APP;
    ui_theme_changed();
    ui_back();
}

// ---- Adding a picture from the card ------------------------------------------

enum { PEEK_W = 72, PEEK_H = 40 };
static struct {
    char path[PATH_CAP_MAX];
    unsigned cursor;
    uint16_t *peek;                     // the selected picture, once nobody presses a key
    bool peeked;
} files;

static unsigned files_up(void) { return relative_path(files.path)[0] != 0; }        // 1 if there is a row ".."

static void forget_peek(void) {
    free(files.peek);
    files.peek = NULL;
    files.peeked = false;
}

static void files_show(void) {
    forget_peek();
    library_open(files.path, LIST_FOLDERS | LIST_PICTURES, NULL);
    if (files.cursor >= library_count() + files_up()) files.cursor = 0;
}

static void files_hide(void) {
    forget_peek();
    library_close();
}

static void files_open(void) {
    if (!files.path[0] || !path_exists(files.path)) snprintf(files.path, sizeof(files.path), "%s", hal_sd_root());
    ui_open(&files_screen);
}

static void files_prepare(void) {
    const unsigned up = files_up(), first = first_row(files.cursor, library_count() + up, ROWS);
    for (unsigned i = first; i < first + ROWS && i < library_count() + up; i++) {
        entry_t *entry = i < up ? NULL : library_entry(i - up);
        char path[PATH_CAP_MAX];
        if (entry && !entry->folder && !entry->size && path_join(path, files.path, entry->name)) entry->size = path_size(path);
    }
}

static const entry_t *files_entry(void) {
    const unsigned up = files_up();
    return files.cursor < up || files.cursor - up >= library_count() ? NULL : library_entry(files.cursor - up);
}

static void files_idle(void) {
    const entry_t *entry = files_entry();
    char path[PATH_CAP_MAX];
    if (files.peeked || !entry || entry->folder || !path_join(path, files.path, entry->name)) return;
    hal_trace("picture preview");
    files.peek = picture_look(path, PEEK_W, PEEK_H);
    files.peeked = ui.dirty = true;
}

static void size_text(char out[16], uint32_t bytes) {
    if (bytes < 1000 * 1024) snprintf(out, 16, "%u KB", (unsigned)(bytes / 1024 + 1));
    else snprintf(out, 16, "%u.%u MB", (unsigned)(bytes >> 20), (unsigned)((bytes >> 10 & 1023) * 10 >> 10));
}

static void files_draw(const colors_t *c) {
    const unsigned up = files_up(), count = library_count() + up, first = first_row(files.cursor, count, ROWS);
    char title[PATH_CAP_MAX + 32];
    snprintf(title, sizeof(title), "Add picture: SD card%s", relative_path(files.path));
    draw_header(title, NULL, c);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        const entry_t *entry = i < up ? NULL : library_entry(i - up);
        const bool picture = entry && !entry->folder;
        const int y = LIST_TOP + (i - first) * ROW_H;
        char right[16] = "";
        if (picture) size_text(right, entry->size);
        if (i == files.cursor) gfx_fill(3, y - 1, 153, ROW_H - 1, c->select);
        gfx_icon(LIST_LEFT, y, picture ? ICON_PICTURE : ICON_FOLDER, 1, c->ink);
        draw_fitted(LIST_LEFT + ICON_GAP, y, entry ? entry->name : ".. up", 122 - gfx_width(right, strlen(right), 100), c->ink);
        draw_right(152, y, right, c->muted);
    }
    const entry_t *entry = files_entry();
    if (entry && !entry->folder) {
        gfx_box(161, 19, PEEK_W + 2, PEEK_H + 2, c->muted);
        if (files.peek) draw_pixels(162, 20, PEEK_W, PEEK_H, files.peek);
        else draw_middle(198, 34, files.peeked ? "No preview" : "...", c->muted);
    }
    gfx_text(162, 68, "Shows .jpg", c->muted, 100);
    gfx_text(162, 81, "and .png", c->muted, 100);
    draw_hint(entry && !entry->folder ? "Enter add  Esc back" : "Enter open  Esc back", c);
}

static void files_go(const char *path, const char *select) {
    snprintf(files.path, sizeof(files.path), "%s", path);
    files.cursor = 0;
    files_show();
    const int found = select ? library_find(select) : -1;
    if (found >= 0) files.cursor = found + files_up();
}

static void files_leave(void) {
    char left[PATH_CAP_MAX], parent[PATH_CAP_MAX];
    strcpy(left, files.path);
    strcpy(parent, files.path);
    path_parent(parent);
    files_go(parent, path_name(left));
}

static void files_key(hal_key_t key) {
    const entry_t *entry = files_entry();
    const bool enter = key.code == KEY_ENTER;
    char path[PATH_CAP_MAX];
    ui.dirty = true;
    if (key.code == KEY_BACK) return ui_back();
    if (files_up() && (key.code == KEY_LEFT || (enter && !entry))) return files_leave();
    if (entry && (enter || (key.code == KEY_RIGHT && entry->folder))) {
        if (!path_join(path, files.path, entry->name)) return ui_toast("That path is too long");
        if (entry->folder) return files_go(path, NULL);
        if (strlen(entry->name) >= sizeof(gallery.added)) return ui_toast("Its file name is too long");
        ui_busy("Preparing picture...");
        if (!picture_add(path, entry->name)) return ui_toast("This picture cannot be used");
        strcpy(gallery.added, entry->name);
        ui_theme_changed();             // it may replace the one in use
        ui_back();
        return ui_toast("Added. Enter to use it");
    }
    if (key.code != KEY_UP && key.code != KEY_DOWN) return;
    const unsigned old = files.cursor;
    files.cursor = moved_cursor(files.cursor, library_count() + files_up(), key.code, 1);
    if (files.cursor != old) forget_peek();
}

const screen_t theme_screen = {.draw = theme_draw, .key = theme_key};
static const screen_t presets_screen = {.show = presets_show, .hide = presets_hide, .draw = presets_draw, .key = presets_key};
static const screen_t place_screen = {.show = place_show, .draw = place_draw, .key = place_key};
static const screen_t custom_screen = {.show = custom_show, .hide = custom_hide, .draw = custom_draw, .key = custom_key};
static const screen_t colors_screen = {.show = custom_show, .hide = custom_hide, .draw = colors_draw, .key = colors_key};
static const screen_t gallery_screen = {.show = gallery_show, .hide = gallery_hide, .prepare = gallery_prepare,
                                        .draw = gallery_draw, .key = gallery_key};
static const screen_t files_screen = {.show = files_show, .hide = files_hide, .prepare = files_prepare,
                                      .draw = files_draw, .key = files_key, .idle = files_idle};
