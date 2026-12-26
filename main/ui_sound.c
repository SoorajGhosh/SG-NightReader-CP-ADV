// Key sounds: where they play, how loud, and which one.
#include "screens.h"
#include <string.h>

static const screen_t list_screen;

static void sound_title(char out[SOUND_NAME], const char *name) {
    snprintf(out, SOUND_NAME, "%s", name + (name[0] == '*'));
}

// ---- Key sounds --------------------------------------------------------------

enum { PLACE, SOUND, VOLUME, SOUND_ROWS };
static unsigned cursor;

static void sound_draw(const colors_t *c) {
    static const char *const places[] = {"Off", "Menus", "Reading", "Both"};        // by `sound_on`
    static const char *const notes[] = {
        "No sound when you press a key", "Menus only, reading stays silent", "While reading, menus stay silent",
        "In the menus and while reading"};
    const settings_t *s = &ui.settings;
    char value[SOUND_NAME + 8], name[SOUND_NAME];
    draw_header("Key sounds", NULL, c);
    snprintf(value, sizeof(value), "< %s >", places[s->sound_on]);
    draw_row(PLACE, cursor == PLACE, ICON_NONE, "Play in", value, c);
    sound_title(name, s->sound);
    gfx_ellipsis(value, 40, name, 150, 6);
    strcat(value, " >");
    draw_row(SOUND, cursor == SOUND, ICON_NONE, "Sound", value, c);
    snprintf(value, sizeof(value), "< %u of %u >", s->sound_volume, VOLUMES);
    draw_row(VOLUME, cursor == VOLUME, ICON_NONE, "Volume", value, c);
    gfx_icon(LIST_LEFT, 74, ICON_SOUND, 2, s->sound_on ? c->ink : c->select);
    for (int i = 0; i < VOLUMES; i++) {
        const int h = 4 + i * 2;
        gfx_fill(42 + i * 8, 98 - h, 6, h, s->sound_on && i < s->sound_volume ? c->ink : c->select);
    }
    gfx_text(LIST_LEFT, 104, notes[s->sound_on], c->muted, 100);
    draw_hint(cursor == SOUND ? "Up/Down  Enter choose  Esc back" : "Up/Down  Left/Right change  Esc back", c);
}

static void sound_key(hal_key_t key) {
    settings_t *s = &ui.settings;
    const int step = key_step(key);
    if (step && cursor == PLACE) s->sound_on = (s->sound_on + 4 + step) % 4;
    if (step && cursor == VOLUME && s->sound_volume + step >= 1 && s->sound_volume + step <= VOLUMES) s->sound_volume += step;
    if (step && cursor != SOUND) {
        ui_sound_changed();
        return sound_play();                    // as it is now
    }
    ui_click();
    if (key.code == KEY_BACK) return ui_back();
    if (cursor == SOUND && (key.code == KEY_ENTER || key.code == KEY_RIGHT)) return ui_open(&list_screen);
    if (key.code == KEY_UP || key.code == KEY_DOWN) cursor = moved_cursor(cursor, SOUND_ROWS, key.code, 1);
}

// ---- Which one ---------------------------------------------------------------

// The built-in ones, the user's own, and a last row to add one. Moving to a sound plays it.
static struct { unsigned cursor; char added[SOUND_NAME]; } list;

static unsigned add_row(void) { return BUILTIN_SOUNDS + library_count(); }

static void list_name(char out[128], unsigned item) {
    if (item < BUILTIN_SOUNDS) {
        strcpy(out, builtin_sounds[item]);
        return;
    }
    snprintf(out, 128, "%s", library_entry(item - BUILTIN_SOUNDS)->name);
    out[strlen(out) - strlen(".raw")] = 0;
}

static void listen(void) {
    char name[128] = "";
    if (list.cursor < add_row()) list_name(name, list.cursor);
    sound_use(name);
    sound_play();
}

static void list_show(void) {
    char path[PATH_CAP_MAX], name[128];
    sound_folder(path, sizeof(path));
    library_open(path, LIST_RAW, NULL);
    const char *wanted = list.added[0] ? list.added : ui.settings.sound;
    list.cursor = 0;
    for (unsigned i = 0; i < add_row(); i++) {
        list_name(name, i);
        if (!strcmp(name, wanted)) list.cursor = i;
    }
    list.added[0] = 0;
    listen();
}

static void list_hide(void) {
    library_close();
    ui_sound_changed();                         // back to the one in use
}

static void list_draw(const colors_t *c) {
    const unsigned count = add_row() + 1, first = first_row(list.cursor, count, ROWS);
    draw_header("Choose a sound", NULL, c);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        char name[128] = "", title[SOUND_NAME];
        if (i < add_row()) list_name(name, i);
        sound_title(title, name);
        const char *right = !name[0] ? "" : !strcmp(name, ui.settings.sound) ? "now" : name[0] == '*' ? "built in" : "";
        draw_row(i - first, i == list.cursor, name[0] ? ICON_SOUND : ICON_ADD, name[0] ? title : "Add your own .wav", right, c);
    }
    draw_hint(list.cursor < BUILTIN_SOUNDS ? "Up/Down listen  Enter use  Esc back"
              : list.cursor < add_row() ? "Enter use  Del remove  Esc back" : "Enter choose a file  Esc back", c);
}

static void remove_sound(unsigned item) {
    if (item != 1) return;
    char name[128];
    list_name(name, list.cursor);
    sound_remove(name);
    if (!strcmp(name, ui.settings.sound)) strcpy(ui.settings.sound, builtin_sounds[0]);
    list_show();
    ui_settings_changed();
    ui_toast("Removed");
}

static void sound_added(const char *name) { snprintf(list.added, sizeof(list.added), "%s", name); }

static void list_key(hal_key_t key) {
    static const char *const sure[] = {"Cancel", "Remove"};
    static const file_kind_t sounds = {
        "Add sound", {"A .wav, its", "first second"}, "Only .wav (PCM) works", LIST_SOUNDS, ICON_SOUND, sound_add, sound_added};
    char name[128];
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_UP || key.code == KEY_DOWN) {
        list.cursor = moved_cursor(list.cursor, add_row() + 1, key.code, 1);
        return listen();
    }
    if (key.code == KEY_ENTER && list.cursor == add_row()) return files_open(&sounds);
    if (key.code == KEY_DELETE && list.cursor >= BUILTIN_SOUNDS && list.cursor < add_row())
        return popup_open("Remove this sound?", "Your own file stays on", "the card.", sure, 2, remove_sound);
    if (key.code != KEY_ENTER) return listen();
    list_name(name, list.cursor);
    if (strlen(name) >= SOUND_NAME) return ui_toast("Its file name is too long");
    strcpy(ui.settings.sound, name);
    if (!ui.settings.sound_on) ui.settings.sound_on = SOUND_APP;
    ui_back();
    sound_play();
}

const screen_t sound_screen = {.draw = sound_draw, .key = sound_key, .own_sound = true};
static const screen_t list_screen = {.show = list_show, .hide = list_hide, .draw = list_draw, .key = list_key, .own_sound = true};
