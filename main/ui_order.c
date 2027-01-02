// The window for putting a series in the user's own order.
#include "order.h"
#include "screens.h"
#include <string.h>

enum { WINDOW_W = 230, WINDOW_H = 120, LINES = 6, LINE_H = 14, TEXT_TOP = 20 };

static struct {
    char path[PATH_CAP_MAX];
    unsigned cursor, from;          // from: where the book in hand was
    bool held, changed, by_name;
} order;

void order_open(const char *path, unsigned cursor) {
    snprintf(order.path, sizeof(order.path), "%s", path);
    order.cursor = cursor;
    order.held = order.changed = order.by_name = false;
    ui_open(&order_screen);
}

static void order_show(void) {
    // Categories have an order of their own.
    const bool root = !strcmp(relative_path(order.path), ui.settings.books);
    library_open(order.path, LIST_FOLDERS | LIST_BOOKS, root ? &ui.settings : NULL);
    if (order.cursor >= library_count()) order.cursor = 0;
}

static const char *name_at(unsigned index) { return library_entry(index)->name; }

static void order_hide(void) {
    if (order.changed && !order_save(relative_path(order.path), order.by_name ? 0 : library_count(), name_at))
        ui_toast("Could not save to SD card");
    order.changed = false;
    library_close();
}

static void order_draw(const colors_t *c) {
    char text[160], name[128];
    gfx_ellipsis(name, sizeof(name), path_name(order.path), WINDOW_W - 60, 0);
    snprintf(text, sizeof(text), "Order: %s", name);
    const corner_t at = draw_window(text, WINDOW_W, WINDOW_H, c);
    const unsigned count = library_count(), first = first_row(order.cursor, count, LINES);
    unsigned folders = 0;
    while (folders < count && library_entry(folders)->folder) folders++;
    for (unsigned i = first; i < count && i < first + LINES; i++) {
        const bool selected = i == order.cursor, held = selected && order.held;
        const int y = at.y + TEXT_TOP + (i - first) * LINE_H;
        const uint16_t ink = held ? c->paper : c->ink;
        if (selected) gfx_fill(at.x + 3, y - 1, WINDOW_W - 6, LINE_H, held ? c->ink : c->select);
        if (i < folders) gfx_icon(at.x + 10, y, ICON_SERIES, 1, ink);
        else {
            snprintf(text, sizeof(text), "%u", i - folders + 1);
            draw_right(at.x + 24, y, text, selected ? ink : c->muted);
        }
        book_title(text, name_at(i));
        (selected ? draw_rolling : draw_fitted)(at.x + 31, y, text, WINDOW_W - 31 - 8, ink);
    }
    gfx_text(at.x + 7, at.y + WINDOW_H - 14, order.held ? "Up/Down move it  Enter put it here" : "Enter pick up  Tab by name  Esc done",
             c->muted, 100);
}

// Folders stay above the books.
static void carry(int step) {
    for (const int way = step < 0 ? -1 : 1; step; step -= way) {
        const unsigned next = order.cursor + way;
        if (next >= library_count() || library_entry(next)->folder != library_entry(order.cursor)->folder) return;
        library_swap(order.cursor, next);
        order.cursor = next;
    }
}

static void order_key(hal_key_t key) {
    ui.dirty = true;
    if (!library_count()) return ui_back();
    if (!order.held) {
        if (key.code == KEY_BACK) return ui_back();
        if (key.code == KEY_TAB) {
            library_sort_by_name();
            order.changed = order.by_name = true;
            return ui_toast("Sorted by name");
        }
        if (key.code != KEY_ENTER) {
            order.cursor = moved_cursor(order.cursor, library_count(), key.code, LINES);
            return;
        }
        order.held = true;
        order.from = order.cursor;
        return;
    }
    switch (key.code) {
        case KEY_UP: return carry(-1);
        case KEY_DOWN: return carry(1);
        case KEY_LEFT: return carry(-LINES);
        case KEY_RIGHT: return carry(LINES);
        case KEY_BACK:                                  // back to where it was
            carry((int)order.from - (int)order.cursor);
            break;
        case KEY_ENTER:
            if (order.from != order.cursor) {
                order.changed = true;
                order.by_name = false;
            }
            break;
        default: return;
    }
    order.held = false;
}

const screen_t order_screen = {.show = order_show, .hide = order_hide, .draw = order_draw, .key = order_key};
