// Choosing a background picture for one theme: its own, a built-in one, or one the user added.
#include "picture.h"
#include "screens.h"
#include <stdlib.h>
#include <string.h>

enum { ADD, NO_PICTURE, BUILTIN, FIRST_OWN, SHOWN = 6, COLUMNS = 3, THUMB_W = 60, THUMB_H = 34 };
static const screen_t gallery_screen, scenes_screen;
static struct {
    const screen_t *from;               // where to go once a picture is chosen
    unsigned theme;                     // a preset, or THEME_CUSTOM
    unsigned cursor, first;
    uint16_t *thumbs[SHOWN];
    bool loaded;
    char added[PICTURE_NAME];           // to select on coming back
} gallery;

static char *chosen(void) {
    return gallery.theme < PRESET_COUNT ? ui.settings.theme_picture[gallery.theme] : ui.settings.picture;
}

static void choose(const char *name) {
    settings_t *s = &ui.settings;
    snprintf(chosen(), PICTURE_NAME, "%s", name);
    s->theme = gallery.theme;
    if (name[0] && !s->picture_on) s->picture_on = PICTURE_APP;
    ui_theme_changed();
    ui_back_to(gallery.from);
}

void gallery_open(unsigned theme) {
    gallery.from = ui_screen();
    gallery.theme = theme;
    ui_open(&gallery_screen);
}

// ---- The user's own ----------------------------------------------------------

static unsigned gallery_count(void) { return library_count() + FIRST_OWN; }

// "cat.jpg.raw" -> "cat.jpg"
static void own_name(char out[128], unsigned item) {
    snprintf(out, 128, "%s", library_entry(item - FIRST_OWN)->name);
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
    const char *wanted = gallery.added[0] ? gallery.added : chosen();
    gallery.cursor = !wanted[0] ? NO_PICTURE : wanted[0] == '*' ? BUILTIN : ADD;
    for (unsigned i = FIRST_OWN; i < gallery_count(); i++) {
        own_name(name, i);
        if (!strcmp(name, wanted)) gallery.cursor = i;
    }
    gallery.added[0] = 0;
}

static void gallery_hide(void) {
    drop_thumbs();
    library_close();
}

// The picture on a tile; empty for none.
static void tile_picture(char out[128], unsigned item) {
    const unsigned colors = gallery.theme < PRESET_COUNT ? gallery.theme : 0;
    out[0] = 0;
    if (item == NO_PICTURE && gallery.theme < PRESET_COUNT) picture_scene_name(out, colors, presets[colors].scene);
    if (item == BUILTIN && chosen()[0] == '*') strcpy(out, chosen());
    else if (item == BUILTIN) picture_scene_name(out, colors, SCENE_BOOKSHELF);
    if (item >= FIRST_OWN) own_name(out, item);
}

static void gallery_prepare(void) {
    const unsigned first = gallery.cursor / SHOWN * SHOWN;
    if (gallery.loaded && gallery.first == first) return;
    drop_thumbs();
    for (unsigned i = first; i < first + SHOWN && i < gallery_count(); i++) {
        char name[128];
        tile_picture(name, i);
        if (name[0]) gallery.thumbs[i - first] = picture_small(name, THUMB_W, THUMB_H);
    }
    gallery.first = first;
    gallery.loaded = true;
}

static bool in_use(unsigned item) {
    char name[128];
    if (item < FIRST_OWN) return item == (!chosen()[0] ? NO_PICTURE : chosen()[0] == '*' ? BUILTIN : FIRST_OWN);
    own_name(name, item);
    return !strcmp(name, chosen());
}

static void gallery_draw(const colors_t *c) {
    const bool preset = gallery.theme < PRESET_COUNT;
    const char *const labels[] = {"Add", preset ? "Default" : "None", "Built-in"};
    char title[40];
    snprintf(title, sizeof(title), "Picture: %s theme", preset ? presets[gallery.theme].name : "Custom");
    draw_header(title, NULL, c);
    for (unsigned i = gallery.first; i < gallery.first + SHOWN && i < gallery_count(); i++) {
        const int at = i - gallery.first, x = 6 + at % COLUMNS * 77, y = 17 + at / COLUMNS * 52;
        const bool selected = i == gallery.cursor;
        char name[128], label[40];
        if (i < FIRST_OWN) strcpy(name, labels[i]);
        else own_name(name, i);
        gfx_ellipsis(label, sizeof(label), name, 66, 4);
        if (selected) gfx_fill(x, y, 74, 51, c->select);
        gfx_box(x, y, 74, 51, selected ? c->ink : c->select);
        if (i == ADD) gfx_icon(x + 25, y + 8, ICON_ADD, 2, c->ink);
        else if (gallery.thumbs[at]) draw_pixels(x + 7, y + 3, THUMB_W, THUMB_H, gallery.thumbs[at]);
        else gfx_box(x + 7, y + 3, THUMB_W, THUMB_H, c->muted);
        draw_middle(x + 37, y + 38, label, selected ? c->ink : c->muted);
        if (in_use(i)) gfx_fill(x + 3, y + 3, 3, THUMB_H, c->ink);
    }
    draw_hint(gallery.cursor < FIRST_OWN ? "Enter select  Esc back" : "Enter use  Del remove  Esc back", c);
}

static void remove_own(unsigned item) {
    if (item != 1) return;
    char name[128];
    own_name(name, gallery.cursor);
    picture_remove(name);
    settings_t *s = &ui.settings;
    if (!strcmp(name, s->picture)) s->picture[0] = 0;
    for (unsigned i = 0; i < PRESET_COUNT; i++) if (!strcmp(name, s->theme_picture[i])) s->theme_picture[i][0] = 0;
    ui_theme_changed();
    gallery_show();
    ui_toast("Removed");
}

static void picture_added(const char *name) {
    snprintf(gallery.added, sizeof(gallery.added), "%s", name);
    ui_theme_changed();                 // it may replace the one in use
}

static void gallery_key(hal_key_t key) {
    static const char *const sure[] = {"Cancel", "Remove"};
    static const file_kind_t pictures = {
        "Add picture", {"Shows .jpg", "and .png"}, "This picture cannot be used", LIST_PICTURES, ICON_PICTURE,
        picture_add, picture_added};
    char name[128];
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_DELETE && gallery.cursor >= FIRST_OWN)
        return popup_open("Remove this picture?", "Your own file stays on", "the card.", sure, 2, remove_own);
    if (key.code != KEY_ENTER) {
        gallery.cursor = moved_in_grid(gallery.cursor, gallery_count(), COLUMNS, key.code);
        return;
    }
    if (gallery.cursor == ADD) return files_open(&pictures);
    if (gallery.cursor == NO_PICTURE) return choose("");
    if (gallery.cursor == BUILTIN) return ui_open(&scenes_screen);
    own_name(name, gallery.cursor);
    if (strlen(name) >= PICTURE_NAME) return ui_toast("Its file name is too long");
    choose(name);
}

// ---- Built in: every scene in the colours of every preset --------------------

enum { SCENE_W = 52, SCENE_H = 29, SCENE_ROWS = 3 };
static struct { unsigned cursor; uint8_t *grey[SCENE_COUNT]; } scenes;

static void scenes_show(void) {
    unsigned preset;
    scene_t scene;
    if (!picture_is_scene(chosen(), &preset, &scene)) {
        preset = gallery.theme < PRESET_COUNT ? gallery.theme : 0;
        scene = presets[preset].scene;
    }
    scenes.cursor = preset * SCENE_COUNT + scene;
    for (unsigned i = 0; i < SCENE_COUNT; i++) scenes.grey[i] = picture_scene(i, SCENE_W, SCENE_H);
}

static void scenes_hide(void) {
    for (unsigned i = 0; i < SCENE_COUNT; i++) {
        free(scenes.grey[i]);
        scenes.grey[i] = NULL;
    }
}

static void draw_scene(int x, int y, const preset_t *preset, const uint8_t *grey) {
    for (int row = 0; grey && row < SCENE_H; row++) {
        if (y + row < ui.strip_y || y + row >= ui.strip_y + STRIP_H) continue;
        uint16_t line[SCENE_W];
        for (int col = 0; col < SCENE_W; col++) {
            uint8_t rgb[3];
            theme_tint(preset, grey[row * SCENE_W + col], rgb);
            line[col] = gfx_dim(gfx_rgb(rgb[0], rgb[1], rgb[2]), ui_pixel_percent());
        }
        gfx_image(x, y + row, SCENE_W, 1, line);
    }
}

static void scenes_draw(const colors_t *c) {
    char name[PICTURE_NAME], title[PICTURE_NAME], right[16];
    const unsigned first = first_row(scenes.cursor / SCENE_COUNT, PRESET_COUNT, SCENE_ROWS) * SCENE_COUNT;
    picture_scene_name(name, scenes.cursor / SCENE_COUNT, scenes.cursor % SCENE_COUNT);
    picture_title(title, name);
    snprintf(right, sizeof(right), "%u/%u", scenes.cursor + 1, PRESET_COUNT * SCENE_COUNT);
    draw_header(title, right, c);
    for (unsigned i = first; i < first + SCENE_ROWS * SCENE_COUNT; i++) {
        const int x = 8 + i % SCENE_COUNT * 57, y = 19 + (i - first) / SCENE_COUNT * 34;
        draw_scene(x, y, &presets[i / SCENE_COUNT], scenes.grey[i % SCENE_COUNT]);
        if (i == scenes.cursor) {
            gfx_box(x - 1, y - 1, SCENE_W + 2, SCENE_H + 2, c->ink);
            gfx_box(x - 2, y - 2, SCENE_W + 4, SCENE_H + 4, c->ink);
        }
    }
    draw_hint("Arrows move  Enter use  Esc back", c);
}

static void scenes_key(hal_key_t key) {
    char name[PICTURE_NAME];
    if (key.code == KEY_BACK) return ui_back();
    if (key.code != KEY_ENTER) {
        scenes.cursor = moved_in_grid(scenes.cursor, PRESET_COUNT * SCENE_COUNT, SCENE_COUNT, key.code);
        return;
    }
    picture_scene_name(name, scenes.cursor / SCENE_COUNT, scenes.cursor % SCENE_COUNT);
    choose(name);
}

static const screen_t gallery_screen = {.show = gallery_show, .hide = gallery_hide, .prepare = gallery_prepare,
                                        .draw = gallery_draw, .key = gallery_key};
static const screen_t scenes_screen = {.show = scenes_show, .hide = scenes_hide, .draw = scenes_draw, .key = scenes_key};
