// Preferences: one button each, with a small window to change it. Themes are in ui_theme.c.
#include "screens.h"
#include <string.h>

typedef enum { SET_BRIGHTNESS, SET_TEXT, SET_THEME, SET_VIEW, SET_SCREEN_OFF, SET_RESET, SET_ABOUT, SET_COUNT } setting_t;
enum { TOP_ROW = 4 };

static const uint8_t text_sizes[] = {100, 125, 150, 200};
static const char *const screen_off[] = {"1 min", "2 min", "5 min", "10 min", "Never"};
static const char *const views[] = {"Grid", "List"};
static unsigned cursor;
static uint8_t before;                  // what Esc in a window goes back to

// ---- The buttons -------------------------------------------------------------

static void settings_draw(const colors_t *c) {
    static const struct { icon_t icon; const char *label, *title; } items[SET_COUNT] = {
        {ICON_LIGHT, "Light", "Brightness"}, {ICON_TEXT, "Text", "Text size"}, {ICON_THEME, "Theme", "Theme"},
        {ICON_GRID, "View", "Book view"}, {ICON_SLEEP, "Sleep", "Screen off after"},
        {ICON_RESET, "Reset", "Reset settings"}, {ICON_INFO, "About", "About"}};
    const settings_t *s = &ui.settings;
    char title[40], light[12], text[8];
    snprintf(title, sizeof(title), "Settings: %s", items[cursor].title);
    snprintf(light, sizeof(light), "%u of %u", s->brightness, BRIGHTNESS_LEVELS);
    snprintf(text, sizeof(text), "%u%%", text_sizes[s->text_size]);
    const char *const values[SET_COUNT] = {
        light, text, s->theme < PRESET_COUNT ? presets[s->theme].name : "Custom", views[!s->grid],
        screen_off[s->screen_off], "All", hal_version()};
    draw_header(title, NULL, c);
    for (unsigned i = 0; i < SET_COUNT; i++) {
        const int x = i < TOP_ROW ? 6 + i * 58 : 35 + (i - TOP_ROW) * 58;
        draw_button(x, i < TOP_ROW ? 17 : 69, 54, 51, items[i].icon, 2, items[i].label, values[i], i == cursor, c);
    }
    draw_hint("Arrows move  Enter change  Esc home", c);
}

// ---- The windows -------------------------------------------------------------

static void brightness_draw(const colors_t *c) {
    char value[24];
    settings_draw(c);
    const corner_t at = draw_window("Brightness", 196, 74, c);
    gfx_icon(at.x + 8, at.y + 27, ICON_SLEEP, 1, c->ink);
    gfx_icon(at.x + 176, at.y + 27, ICON_LIGHT, 1, c->ink);
    for (int i = 0; i < BRIGHTNESS_LEVELS; i++)
        gfx_fill(at.x + 28 + i * 14, at.y + 24, 11, 18, i < ui.settings.brightness ? c->ink : c->select);
    snprintf(value, sizeof(value), "<  %u of %u  >", ui.settings.brightness, BRIGHTNESS_LEVELS);
    draw_middle(LCD_W / 2, at.y + 44, value, c->ink);
    draw_middle(LCD_W / 2, at.y + 59, "Left/Right  Enter keep", c->muted);
}

static void brightness_key(hal_key_t key) {
    if (key_step(key)) ui_change_brightness(key_step(key));
    if (key.code == KEY_BACK) ui_change_brightness(before - ui.settings.brightness);
    if (key.code == KEY_BACK || key.code == KEY_ENTER) ui_back();
}

static void text_draw(const colors_t *c) {
    char value[16];
    const unsigned size = text_sizes[ui.settings.text_size];
    const char *sample = size > 150 ? "The moon rose" : "The moon rose slowly";
    settings_draw(c);
    const corner_t at = draw_window("Text size", 210, 86, c);
    snprintf(value, sizeof(value), "<  %u%%  >", size);
    draw_middle(LCD_W / 2, at.y + 20, value, c->ink);
    gfx_fill(at.x + 10, at.y + 36, 190, 1, c->select);
    gfx_text((LCD_W - gfx_width(sample, strlen(sample), size)) / 2, at.y + 53 - 6 * (int)size / 100, sample, c->ink, size);
    draw_middle(LCD_W / 2, at.y + 70, "Left/Right  Enter keep", c->muted);
}

static void text_key(hal_key_t key) {
    const int next = ui.settings.text_size + key_step(key);
    if (next >= 0 && next < (int)COUNT(text_sizes)) ui.settings.text_size = next;
    if (key.code == KEY_BACK) ui.settings.text_size = before;
    ui_settings_changed();
    if (key.code == KEY_BACK || key.code == KEY_ENTER) ui_back();
}

static const screen_t brightness_screen = {.draw = brightness_draw, .key = brightness_key};
static const screen_t text_screen = {.draw = text_draw, .key = text_key};

// ---- Choices -----------------------------------------------------------------

static void choose_view(unsigned item) {
    ui.settings.grid = item == 0;
    ui_settings_changed();
}

static void choose_screen_off(unsigned item) {
    ui.settings.screen_off = item;
    ui_settings_changed();
}

static void reset(unsigned item) {
    if (item != 1) return;
    settings_t fresh;
    store_defaults(&fresh);
    // Only preferences: the books folder, categories and the last book stay.
    strcpy(fresh.books, ui.settings.books);
    strcpy(fresh.last, ui.settings.last);
    memcpy(fresh.category, ui.settings.category, sizeof(fresh.category));
    fresh.categories = ui.settings.categories;
    ui.settings = fresh;
    hal_backlight(fresh.brightness);
    ui_theme_changed();
    ui_toast("Settings reset");
}

static void nothing(unsigned item) { (void)item; }

static void change(void) {
    static const char *const sure[] = {"Cancel", "Reset"}, *const close[] = {"Close"};
    char version[32];
    switch ((setting_t)cursor) {
        case SET_BRIGHTNESS:
            before = ui.settings.brightness;
            return ui_open(&brightness_screen);
        case SET_TEXT:
            before = ui.settings.text_size;
            return ui_open(&text_screen);
        case SET_THEME: return ui_open(&theme_screen);
        case SET_VIEW:
            popup_open("Book view", NULL, NULL, views, COUNT(views), choose_view);
            return popup_now(!ui.settings.grid);
        case SET_SCREEN_OFF:
            popup_open("Screen off after", NULL, NULL, screen_off, COUNT(screen_off), choose_screen_off);
            return popup_now(ui.settings.screen_off);
        case SET_RESET: return popup_open("Reset settings?", "Books, places, stats and", "pictures are kept.", sure, 2, reset);
        default:
            snprintf(version, sizeof(version), "Version %s", hal_version());
            popup_open("SG-NightReader", version, "For reading in the dark.", close, 1, nothing);
    }
}

static void settings_key(hal_key_t key) {
    static const uint8_t below[TOP_ROW] = {4, 5, 5, 6}, above[] = {0, 1, 3};
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_ENTER) return change();
    if (key.code == KEY_DOWN && cursor < TOP_ROW) cursor = below[cursor];
    else if (key.code == KEY_UP && cursor >= TOP_ROW) cursor = above[cursor - TOP_ROW];
    else if (key_step(key)) cursor = moved_in_grid(cursor, SET_COUNT, SET_COUNT, key.code);
    ui.dirty = true;
}

const screen_t settings_screen = {.draw = settings_draw, .key = settings_key};
