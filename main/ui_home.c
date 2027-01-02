// The first screen, and the last three books.
#include "covers.h"
#include "screens.h"
#include <stdlib.h>
#include <string.h>

// ---- Home --------------------------------------------------------------------

static const struct { icon_t icon; const char *label; const screen_t *screen; } tiles[] = {
    {ICON_RECENT, "Recent", &recent_screen}, {ICON_BOOKS, "Books", &books_screen},
    {ICON_WIFI, "Upload", NULL},
    {ICON_STATS, "Stats", &stats_screen}, {ICON_SETTINGS, "Settings", &settings_screen},
};
static unsigned home_cursor;
static bool on_book;                    // the book at the top is selected, not an icon

static bool has_book(void) { return ui.settings.last[0] != 0; }

static void draw_last_book(const colors_t *c) {
    const stat_t *stat = stats_find_path(ui.settings.last);
    char title[128], percent[8] = "";
    book_title(title, ui.settings.last);
    if (stat) percent_text(percent, stat->permille);
    if (on_book) {
        gfx_fill(4, 16, LCD_W - 8, 25, c->select);
        gfx_box(4, 16, LCD_W - 8, 25, c->ink);
    }
    draw_rolling(LIST_LEFT, 19, title, 180, c->ink);
    draw_right(LIST_RIGHT, 19, percent, c->ink);
    if (stat) draw_bar(LIST_LEFT, 33, LIST_RIGHT - LIST_LEFT, 4, stat->permille, on_book ? c->paper : c->select, c);
}

static void home_draw(const colors_t *c) {
    draw_header("SG-NightReader", NULL, c);
    if (!ui.sd_ok) {
        gfx_text(LIST_LEFT, 40, "No SD card found.", c->ink, 100);
        gfx_text(LIST_LEFT, 56, "Insert it and press Enter.", c->ink, 100);
        return;
    }
    if (has_book()) draw_last_book(c);
    else gfx_text(LIST_LEFT, 22, "Welcome! Open Books to begin.", c->ink, 100);
    for (unsigned i = 0; i < COUNT(tiles); i++)                 // the last name is the longest
        draw_button(4 + i * 45, 44, i == COUNT(tiles) - 1 ? 52 : 43, 66, tiles[i].icon, 3, tiles[i].label, NULL, !on_book && i == home_cursor, c);
    draw_hint(on_book ? "Enter read  Down menu" : has_book() ? "Enter open  Up last book" : "Left/Right move  Enter open", c);
}

static void read_last(void) {
    char path[PATH_CAP_MAX];
    card_path(path, ui.settings.last);
    reader_open(path);
}

static void home_key(hal_key_t key) {
    ui.dirty = true;
    if (!has_book()) on_book = false;
    if (key.code == KEY_UP) on_book = has_book();
    if (key.code == KEY_DOWN) on_book = false;
    if (key_step(key) && !on_book) home_cursor = (home_cursor + COUNT(tiles) + key_step(key)) % COUNT(tiles);
    const bool open = key.code == KEY_ENTER && !on_book;
    if (key.ch == 'w' || (open && tiles[home_cursor].icon == ICON_WIFI)) return share_open();
    if (open) ui_open(tiles[home_cursor].screen);
    else if (key.code == KEY_ENTER || (key.ch == ' ' && has_book())) read_last();
}

// ---- Recent ------------------------------------------------------------------

static struct {
    stat_t *books[MAX_RECENT], *chosen;
    uint16_t *covers[MAX_RECENT];
    unsigned count, cursor;
} recent;

static void recent_hide(void) {
    for (unsigned i = 0; i < MAX_RECENT; i++) {
        free(recent.covers[i]);
        recent.covers[i] = NULL;
    }
}

static void recent_show(void) {
    recent_hide();
    recent.count = stats_recent(recent.books);
    if (recent.cursor >= recent.count) recent.cursor = 0;
    for (unsigned i = 0; i < recent.count; i++)
        recent.covers[i] = cover_load(path_name(recent.books[i]->path), recent.books[i]->size, false);
    ui.dirty = true;
}

static void recent_draw(const colors_t *c) {
    char right[16];
    snprintf(right, sizeof(right), "%u of %u", recent.count, MAX_RECENT);
    draw_header("Recent", right, c);
    if (!recent.count) {
        gfx_text(LIST_LEFT, 40, "Nothing here yet.", c->ink, 100);
        gfx_text(LIST_LEFT, 56, "Books appear once you are past 1%.", c->muted, 100);
    }
    for (unsigned i = 0; i < recent.count; i++) {
        const stat_t *book = recent.books[i];
        const int y = LIST_TOP + i * 35;
        const bool selected = i == recent.cursor;
        char title[128], text[16], line[24];
        if (selected) gfx_fill(3, y - 1, LCD_W - 6, 34, c->select);
        book_title(title, book->path);
        // The cover is cut to the row: 26 x 32 of its 38 lines.
        draw_cover(LIST_LEFT, y, TILE_W, 32, recent.covers[i], title, c);
        (selected ? draw_rolling : draw_fitted)(40, y + 1, title, 154, c->ink);
        percent_text(text, book->permille);
        draw_right(LIST_RIGHT, y + 1, text, c->ink);
        time_text(text, book->seconds);
        snprintf(line, sizeof(line), "Read %s", text);
        const int end = gfx_text(40, y + 14, line, c->muted, 100);
        if (book->pinned) {
            gfx_icon(end + 12, y + 14, ICON_PIN, 1, c->ink);
            gfx_text(end + 25, y + 14, "Pinned", c->muted, 100);
        }
        draw_bar(40, y + 28, LIST_RIGHT - 40, 3, book->permille, selected ? c->paper : c->select, c);
    }
    draw_hint(recent.count ? "Enter read  Tab options" : "Esc back", c);
}

static void read_chosen(void) {
    char path[PATH_CAP_MAX];
    card_path(path, recent.chosen->path);
    reader_open(path);
}

static void clear_history(unsigned item) {
    if (item != 1) return;
    for (unsigned i = 0; i < stats_count(); i++)
        if (!stats_at(i)->pinned) stats_at(i)->opened = 0;
    ui_stats_changed();
    ui_save();
    recent_show();
}

static void recent_option(unsigned item) {
    static const char *const sure[] = {"Cancel", "Clear"};
    switch (item) {
        case 0: return read_chosen();
        case 1: toggle_pin(recent.chosen->path, recent.chosen->size); break;
        case 2:
            recent.chosen->opened = 0;
            recent.chosen->pinned = false;
            break;
        default:
            popup_open("Clear Recent?", "Pinned books stay. Your places", "and bookmarks are kept.", sure, 2, clear_history);
            return;
    }
    ui_stats_changed();
    ui_save();
    recent_show();
}

static void recent_key(hal_key_t key) {
    if (key.code == KEY_BACK) return ui_back();
    if (!recent.count) return;
    recent.chosen = recent.books[recent.cursor];
    if (key.code == KEY_ENTER) read_chosen();
    else if (key.code == KEY_TAB) {
        const char *const items[] = {"Read", recent.chosen->pinned ? "Unpin" : "Pin", "Remove from Recent", "Clear history"};
        char title[128];
        book_title(title, recent.chosen->path);
        popup_open(title, NULL, NULL, items, COUNT(items), recent_option);
    } else recent.cursor = moved_cursor(recent.cursor, recent.count, key.code, 1);
}

const screen_t home_screen = {.draw = home_draw, .key = home_key};
const screen_t recent_screen = {.show = recent_show, .hide = recent_hide, .draw = recent_draw, .key = recent_key};
