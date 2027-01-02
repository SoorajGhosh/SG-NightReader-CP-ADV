// Walking through folders: the books as a grid or a list, and changing folders.
#include "book.h"
#include "covers.h"
#include "screens.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

enum { GRID_COLS = 6, GRID_ROWS = 2, GRID = GRID_COLS * GRID_ROWS };

static struct {
    char base[PATH_CAP_MAX], path[PATH_CAP_MAX];    // Esc at `base` leaves the screen
    char title[32];
    char chosen[PATH_CAP_MAX];                      // the entry the options are about
    uint32_t chosen_size;
    bool hide_categories, folders_only;
    unsigned cursor, tiles_first;
    uint16_t *tiles[GRID];
    bool tiles_ready;
    char select[128];               // to find again after a change of order
} browse;

static bool grid(void) { return ui.settings.grid && !browse.folders_only; }

static bool is_books_root(const char *path) { return !strcmp(relative_path(path), ui.settings.books); }

bool is_category(const char *path) {
    char parent[PATH_CAP_MAX];
    snprintf(parent, sizeof(parent), "%s", path);
    path_parent(parent);
    return is_books_root(parent) && store_category(&ui.settings, path_name(path)) >= 0;
}

// ---- Changes, from here and from the web page ---------------------------------

static void drop_category(const char *name) {
    settings_t *s = &ui.settings;
    const int at = store_category(s, name);
    if (at < 0) return;
    s->categories--;
    memmove(s->category[at], s->category[at + 1], (s->categories - at) * FOLDER_NAME);
    ui_settings_changed();
}

// The card ignores case, so "oz" to "Oz" finds itself: that goes through another name.
static bool rename_path(const char *from, const char *to) {
    if (strcasecmp(from, to)) return !rename(from, to);
    char between[PATH_CAP_MAX], parent[PATH_CAP_MAX];
    strcpy(parent, from);
    path_parent(parent);
    if (!path_join(between, parent, "renaming~") || rename(from, between)) return false;
    if (!rename(between, to)) return true;
    rename(between, from);
    return false;
}

const char *path_move(const char *from, const char *to) {
    char parent[PATH_CAP_MAX];
    strcpy(parent, to);
    path_parent(parent);
    const bool category = is_category(from), stays = is_books_root(parent);
    if (category && stays && strlen(path_name(to)) >= FOLDER_NAME) return "Its name is too long: 31 letters";
    if (strcasecmp(from, to) && path_exists(to)) return "That name is already used there";
    if (!rename_path(from, to)) return "The card did not accept it";
    if (category && stays) strcpy(ui.settings.category[store_category(&ui.settings, path_name(from))], path_name(to));
    else if (category) drop_category(path_name(from));
    folder_moved(from, to);
    return NULL;
}

const char *folder_delete(const char *path) {
    const bool category = is_category(path);
    if (rmdir(path)) return "It is not empty";
    if (category) drop_category(path_name(path));
    return NULL;
}

// ---- Grid pictures -----------------------------------------------------------

static void drop_tiles(void) {
    for (unsigned i = 0; i < GRID; i++) {
        free(browse.tiles[i]);
        browse.tiles[i] = NULL;
    }
    browse.tiles_ready = false;
}

static const char *book_name(const entry_t *entry) { return entry->folder ? entry->only : entry->name; }

static bool category_entry(const entry_t *entry) {
    return entry->folder && is_books_root(browse.path) && store_category(&ui.settings, entry->name) >= 0;
}

static void look_up(entry_t *entry) { library_look_up(entry, category_entry(entry)); }

static void browse_prepare(void) {
    const unsigned page = grid() ? GRID : ROWS;
    const unsigned first = grid() ? browse.cursor / GRID * GRID : first_row(browse.cursor, library_count(), ROWS);
    for (unsigned i = first; i < first + page && i < library_count(); i++) look_up(library_entry(i));
    if (!grid() || (browse.tiles_ready && browse.tiles_first == first)) return;
    drop_tiles();
    for (unsigned i = first; i < first + GRID && i < library_count(); i++) {
        const entry_t *entry = library_entry(i);
        if (book_name(entry)) browse.tiles[i - first] = cover_load(book_name(entry), entry->size, false);
    }
    browse.tiles_first = first;
    browse.tiles_ready = true;
}

static void entry_path(char out[PATH_CAP_MAX], const entry_t *entry) {
    char folder[PATH_CAP_MAX];
    path_join(folder, browse.path, entry->name);
    if (entry->only) path_join(out, folder, entry->only);
    else strcpy(out, folder);
}

// While nobody presses a key, take the cover of one more book on this page.
static void browse_idle(void) {
    if (!grid() || !browse.tiles_ready) return;
    for (unsigned i = browse.tiles_first; i < browse.tiles_first + GRID && i < library_count(); i++) {
        const entry_t *entry = library_entry(i);
        const char *name = book_name(entry);
        if (!name || browse.tiles[i - browse.tiles_first] || cover_state(name, entry->size) != COVER_MISSING) continue;
        char path[PATH_CAP_MAX];
        entry_path(path, entry);
        hal_trace("cover");
        // Also for a book that does not open: its empty cover file stops further tries.
        book_open(path);
        cover_make(name, entry->size);
        book_close();
        browse.tiles[i - browse.tiles_first] = cover_load(name, entry->size, false);
        ui.dirty = true;
        return;
    }
}

// ---- Browsing ----------------------------------------------------------------

static void browse_show(void) {
    drop_tiles();
    const unsigned what = browse.folders_only ? LIST_FOLDERS : LIST_FOLDERS | LIST_BOOKS;
    if (!library_open(browse.path, what, browse.hide_categories && is_books_root(browse.path) ? &ui.settings : NULL)) {
        strcpy(browse.path, browse.base);           // the folder has gone
        library_open(browse.path, what, NULL);
    }
    const int found = browse.select[0] ? library_find(browse.select) : -1;
    if (found >= 0) browse.cursor = found;
    browse.select[0] = 0;
    if (browse.cursor >= library_count()) browse.cursor = library_count() ? library_count() - 1 : 0;
}

static void browse_hide(void) {
    drop_tiles();
    library_close();
}

static void go_to(const char *path, const char *select) {
    char wanted[PATH_CAP_MAX];
    snprintf(wanted, sizeof(wanted), "%s", path);
    strcpy(browse.path, wanted);
    browse.cursor = 0;
    browse_show();
    const int found = select ? library_find(select) : -1;
    if (found >= 0) browse.cursor = found;
    ui.dirty = true;
}

static void start(const char *path, const char *title, bool hide_categories, bool folders_only) {
    snprintf(browse.base, sizeof(browse.base), "%s", path);
    strcpy(browse.path, browse.base);
    snprintf(browse.title, sizeof(browse.title), "%s", title ? title : path_name(path));
    browse.hide_categories = hide_categories;
    browse.folders_only = folders_only;
    browse.cursor = 0;
    ui_open(&browse_screen);
}

void browse_open(const char *path, const char *title, bool hide_categories) { start(path, title, hide_categories, false); }

void browse_edit(void) {
    char path[PATH_CAP_MAX];
    books_path(path);
    start(path, "Edit folders", false, true);
}

static icon_t icon_for(const entry_t *entry) {
    if (!entry->folder) return ICON_BOOK;
    if (category_entry(entry)) return ICON_TAG;
    return entry->only ? ICON_BOOK : entry->books > 1 ? ICON_SERIES : ICON_FOLDER;
}

static void entry_note(char out[24], const entry_t *entry) {
    out[0] = 0;
    if (entry->progress == -2) return;
    if (!book_name(entry) || browse.folders_only) snprintf(out, 24, entry->books == 1 ? "1 book" : "%d books", entry->books);
    else if (entry->progress < 0) strcpy(out, "new");
    else percent_text(out, entry->progress);
}

static void draw_tile(int x, int y, const entry_t *entry, const uint16_t *pixels, bool selected, const colors_t *c) {
    char title[128];
    book_title(title, entry->name);
    if (entry->folder && !entry->only) {
        const icon_t icon = icon_for(entry);
        if (icon == ICON_SERIES) {                      // a stack of books
            gfx_box(x + 4, y - 2, TILE_W, TILE_H - 2, c->muted);
            gfx_fill(x + 2, y, TILE_W, TILE_H - 2, c->paper);
            gfx_box(x + 2, y, TILE_W, TILE_H - 2, c->muted);
            draw_cover(x, y + 2, TILE_W, TILE_H - 2, NULL, title, c);
        } else {
            gfx_box(x, y, TILE_W, TILE_H, c->muted);
            gfx_icon(x + 1, y + 7, icon, 2, c->ink);
        }
    } else draw_cover(x, y, TILE_W, TILE_H, pixels, title, c);
    if (entry->progress > 0) draw_bar(x, y + TILE_H - 2, TILE_W, 2, entry->progress, c->select, c);
    if (selected) {
        gfx_box(x - 3, y - 3, TILE_W + 6, TILE_H + 6, c->ink);
        gfx_box(x - 2, y - 2, TILE_W + 4, TILE_H + 4, c->ink);
    }
}

static void browse_draw(const colors_t *c) {
    const unsigned count = library_count();
    char title[160], right[24];
    if (!strcmp(browse.path, browse.base)) snprintf(title, sizeof(title), "%s", browse.title);
    else snprintf(title, sizeof(title), "%s > %.120s", browse.title, path_name(browse.path));
    snprintf(right, sizeof(right), "%u", count);
    draw_header(title, right, c);
    if (!count) {
        gfx_text(LIST_LEFT, 44, browse.folders_only ? "No folders here." : "No EPUBs or folders here.", c->ink, 100);
        draw_hint("Esc back", c);
        return;
    }
    if (!grid()) {
        const unsigned first = first_row(browse.cursor, count, ROWS);
        for (unsigned i = first; i < count && i < first + ROWS; i++) {
            const entry_t *entry = library_entry(i);
            char name[128];
            book_title(name, entry->name);
            entry_note(right, entry);
            draw_row(i - first, i == browse.cursor, icon_for(entry), name, right, c);
        }
        draw_hint(browse.folders_only ? "Enter edit  Right look inside" : "Enter open  V grid  O order  Tab more", c);
        return;
    }
    const unsigned first = browse.cursor / GRID * GRID;
    for (unsigned i = first; i < count && i < first + GRID; i++) {
        const unsigned at = i - first;
        draw_tile(13 + at % GRID_COLS * 38, 19 + at / GRID_COLS * 45, library_entry(i),
                  browse.tiles_ready ? browse.tiles[at] : NULL, i == browse.cursor, c);
    }
    const entry_t *entry = library_entry(browse.cursor);
    char name[128];
    book_title(name, entry->name);
    entry_note(right, entry);
    draw_rolling(LIST_LEFT, 109, name, LIST_RIGHT - LIST_LEFT - 8 - gfx_width(right, strlen(right), 100), c->ink);
    draw_right(LIST_RIGHT, 109, right, c->ink);
    draw_hint("Enter open  V list  O order  Tab more", c);
}

static void open_entry(entry_t *entry) {
    look_up(entry);
    char path[PATH_CAP_MAX];
    entry_path(path, entry);
    if (entry->folder && !entry->only) go_to(path, NULL);
    else reader_open(path);
}

static void arrange(void) {
    char path[PATH_CAP_MAX], name[sizeof(browse.select)];
    snprintf(name, sizeof(name), "%s", library_entry(browse.cursor)->name);
    strcpy(path, browse.path);
    strcpy(browse.select, name);
    // Categories are not in that list, so the row is another one there.
    unsigned skipped = 0;
    for (unsigned i = 0; i < browse.cursor; i++) skipped += category_entry(library_entry(i));
    order_open(path, browse.cursor - skipped);
}

static void book_option(unsigned item) {
    char path[PATH_CAP_MAX];
    snprintf(path, sizeof(path), "%s", browse.chosen);
    entry_t *entry = library_entry(browse.cursor);
    switch (item) {
        case 0: open_entry(entry); break;
        case 1: case 2: move_open(path, item == 1); break;
        case 3: arrange(); break;
        default:
            entry_path(path, entry);
            toggle_pin(relative_path(path), entry->size);
    }
}

static void options(entry_t *entry) {
    look_up(entry);
    path_join(browse.chosen, browse.path, entry->name);
    if (entry->folder && !entry->only) return edit_open(browse.chosen);
    char path[PATH_CAP_MAX], title[128];
    entry_path(path, entry);
    const stat_t *stat = stats_find(relative_path(path), entry->size);
    const char *const items[] = {"Read", "Move to category", "Move to series", "Change order", stat && stat->pinned ? "Unpin from Recent" : "Pin in Recent"};
    book_title(title, entry->name);
    popup_open(title, NULL, NULL, items, COUNT(items), book_option);
}

static void leave_folder(void) {
    if (!strcmp(browse.path, browse.base)) return ui_back();
    char left[PATH_CAP_MAX], parent[PATH_CAP_MAX];
    strcpy(left, browse.path);
    strcpy(parent, browse.path);
    path_parent(parent);
    go_to(parent, path_name(left));
}

static void browse_key(hal_key_t key) {
    if (key.code == KEY_BACK) return leave_folder();
    if (key.ch == 'v' && !browse.folders_only) {
        ui.settings.grid = !ui.settings.grid;
        ui_settings_changed();
        return;
    }
    if (!library_count()) return;
    if (key.ch == 'o' && !browse.folders_only) return arrange();
    entry_t *entry = library_entry(browse.cursor);
    if (browse.folders_only) {
        char path[PATH_CAP_MAX];
        path_join(path, browse.path, entry->name);
        if (key.code == KEY_ENTER || key.code == KEY_TAB) edit_open(path);
        else if (key.code == KEY_RIGHT) go_to(path, NULL);
        else if (key.code == KEY_LEFT) { if (strcmp(browse.path, browse.base)) leave_folder(); }
        else browse.cursor = moved_cursor(browse.cursor, library_count(), key.code, 1);
    } else if (key.code == KEY_ENTER) open_entry(entry);
    else if (key.code == KEY_TAB) options(entry);
    else if (!grid()) browse.cursor = moved_cursor(browse.cursor, library_count(), key.code, ROWS);
    else browse.cursor = moved_in_grid(browse.cursor, library_count(), GRID_COLS, key.code);
}

void toggle_pin(const char *path, uint32_t size) {
    stat_t *stat = stats_record(path, size);
    if (!stat) return;
    if (!stat->pinned && stats_pinned() >= MAX_RECENT) return ui_toast("Unpin a book first: 3 at most");
    stat->pinned = !stat->pinned;
    ui_stats_changed();
    ui_save();
    ui_toast(stat->pinned ? "Pinned in Recent" : "Unpinned");
}

// ---- Editing a folder --------------------------------------------------------

typedef enum { EDIT_RENAME, EDIT_ORDER, EDIT_CATEGORY, EDIT_MOVE, EDIT_DELETE } edit_t;
static struct {
    char path[PATH_CAP_MAX];
    edit_t rows[5];
    unsigned count, cursor, books;
} edit;

void edit_open(const char *path) {
    snprintf(edit.path, sizeof(edit.path), "%s", path);
    edit.cursor = 0;
    ui_open(&edit_screen);
}

static void edit_show(void) {
    char parent[PATH_CAP_MAX];
    strcpy(parent, edit.path);
    path_parent(parent);
    edit.count = 0;
    edit.rows[edit.count++] = EDIT_RENAME;
    edit.rows[edit.count++] = EDIT_ORDER;
    if (is_books_root(parent)) edit.rows[edit.count++] = EDIT_CATEGORY;
    if (!is_category(edit.path)) edit.rows[edit.count++] = EDIT_MOVE;
    edit.rows[edit.count++] = EDIT_DELETE;
    if (edit.cursor >= edit.count) edit.cursor = 0;
    edit.books = library_books(edit.path, 2);
}

static void edit_draw(const colors_t *c) {
    char title[80], right[24];
    snprintf(title, sizeof(title), "Edit folder: %.60s", path_name(edit.path));
    snprintf(right, sizeof(right), edit.books == 1 ? "1 book" : "%u books", edit.books);
    draw_header(title, right, c);
    for (unsigned i = 0; i < edit.count; i++) {
        const bool selected = i == edit.cursor;
        switch (edit.rows[i]) {
            case EDIT_RENAME: draw_row(i, selected, ICON_EDIT, "Rename", "", c); break;
            case EDIT_ORDER: draw_row(i, selected, ICON_SERIES, "Change order", "books inside", c); break;
            case EDIT_CATEGORY: draw_row(i, selected, ICON_TAG, "Use as a category", is_category(edit.path) ? "< Yes >" : "< No >", c); break;
            case EDIT_MOVE: draw_row(i, selected, ICON_FOLDER, "Move to category", "", c); break;
            default: draw_row(i, selected, ICON_FOLDER, "Delete folder", "empty only", c);
        }
    }
    gfx_text(LIST_LEFT, 94, "Books are never deleted here.", c->muted, 100);
    gfx_text(LIST_LEFT, 107, "Your places survive a move.", c->muted, 100);
    draw_hint("Enter select  Esc back", c);
}

static void rename_folder(const char *name) {
    char to[PATH_CAP_MAX], parent[PATH_CAP_MAX];
    strcpy(parent, edit.path);
    path_parent(parent);
    if (!strcmp(name, path_name(edit.path))) return;
    if (!path_join(to, parent, name)) return ui_toast("That path is too long");
    const char *problem = path_move(edit.path, to);
    if (problem) return ui_toast(problem);
    strcpy(edit.path, to);
    ui_toast("Renamed");
}

static void toggle_category(void) {
    settings_t *s = &ui.settings;
    const char *name = path_name(edit.path);
    if (is_category(edit.path)) drop_category(name);
    else if (s->categories == MAX_CATEGORIES) return ui_toast("All 16 categories are used");
    else if (strlen(name) >= FOLDER_NAME) return ui_toast("Its name is too long: 31 letters");
    else strcpy(s->category[s->categories++], name);
    ui_settings_changed();
    edit_show();
}

static void delete_folder(unsigned item) {
    if (item != 1) return;
    const char *problem = folder_delete(edit.path);
    if (problem) return ui_toast(problem);
    ui_back();
    ui_toast("Folder deleted");
}

static void edit_key(hal_key_t key) {
    static const char *const sure[] = {"Cancel", "Delete"};
    if (key.code == KEY_BACK) return ui_back();
    const edit_t row = edit.rows[edit.cursor];
    if (row == EDIT_CATEGORY && (key_step(key) || key.code == KEY_ENTER)) return toggle_category();
    if (key.code != KEY_ENTER) {
        if (!key_step(key)) edit.cursor = moved_cursor(edit.cursor, edit.count, key.code, 1);
        return;
    }
    switch (row) {
        case EDIT_RENAME: ask_name("Rename folder", path_name(edit.path), "Places and bookmarks are kept.", rename_folder); break;
        case EDIT_ORDER: order_open(edit.path, 0); break;
        case EDIT_MOVE: move_open(edit.path, true); break;
        case EDIT_DELETE:
            popup_open("Delete this folder?", "Only an empty folder", "can be deleted.", sure, 2, delete_folder);
            break;
        default: break;
    }
}

// ---- Moving a book or a series -----------------------------------------------

static struct {
    char from[PATH_CAP_MAX], zone[PATH_CAP_MAX];    // zone: the category or main folder whose series are listed
    bool to_category;
    unsigned cursor;
} move;

void move_open(const char *path, bool to_category) {
    snprintf(move.from, sizeof(move.from), "%s", path);
    move.to_category = to_category;
    move.cursor = 0;
    ui_open(&move_screen);
}

static void move_show(void) {
    books_path(move.zone);
    if (move.to_category) return;
    // Inside "Fiction/Oz/book" or "Fiction/book", offer the series of Fiction.
    char at[PATH_CAP_MAX];
    strcpy(at, move.from);
    while (strlen(at) > strlen(move.zone)) {
        if (is_category(at)) {
            strcpy(move.zone, at);
            break;
        }
        path_parent(at);
    }
    library_open(move.zone, LIST_FOLDERS, is_books_root(move.zone) ? &ui.settings : NULL);
}

static void move_hide(void) { library_close(); }

// The folders, then "no folder of its own", then a new one.
static unsigned move_targets(void) { return move.to_category ? ui.settings.categories : library_count(); }

static void move_draw(const colors_t *c) {
    char name[128], title[160];
    book_title(name, move.from);
    snprintf(title, sizeof(title), "Move \"%.100s\" to", name);
    draw_header(title, "", c);
    const unsigned n = move_targets(), count = n + 2, first = first_row(move.cursor, count, ROWS);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        const bool selected = i == move.cursor;
        if (i < n) draw_row(i - first, selected, move.to_category ? ICON_TAG : ICON_SERIES,
                            move.to_category ? ui.settings.category[i] : library_entry(i)->name, "", c);
        else if (i == n) draw_row(i - first, selected, ICON_FOLDER, move.to_category ? "Not sorted" : "No series", "", c);
        else draw_row(i - first, selected, ICON_ADD, move.to_category ? "New category" : "New series", "", c);
    }
    draw_hint("Enter move  Esc cancel", c);
}

static void move_into(const char *folder) {
    char to[PATH_CAP_MAX];
    if (!path_join(to, folder, path_name(move.from))) return ui_toast("That path is too long");
    if (!strcmp(to, move.from)) return ui_toast("It is already there");
    const size_t n = strlen(move.from);
    if (!strncmp(folder, move.from, n) && (!folder[n] || folder[n] == '/')) return ui_toast("A folder cannot go into itself");
    const char *problem = path_move(move.from, to);
    if (problem) return ui_toast(problem);
    const bool edited = !strcmp(edit.path, move.from);
    ui_back();
    if (edited && ui_screen() == &edit_screen) {
        strcpy(edit.path, to);
        edit_show();
    }
    ui_toast("Moved");
}

static void new_series(const char *name) {
    char folder[PATH_CAP_MAX];
    if (!path_join(folder, move.zone, name)) return ui_toast("That path is too long");
    if (!path_exists(folder) && mkdir(folder, 0775)) return ui_toast("Could not create the folder");
    move_into(folder);
}

static void move_key(hal_key_t key) {
    const unsigned n = move_targets();
    if (key.code == KEY_BACK) return ui_back();
    if (key.code != KEY_ENTER) {
        move.cursor = moved_cursor(move.cursor, n + 2, key.code, ROWS);
        return;
    }
    char folder[PATH_CAP_MAX];
    if (move.cursor == n) return move_into(move.zone);
    if (move.cursor > n) {
        if (move.to_category) return category_ask();
        return ask_name("New series", "", "A folder for its books.", new_series);
    }
    path_join(folder, move.zone, move.to_category ? ui.settings.category[move.cursor] : library_entry(move.cursor)->name);
    move_into(folder);
}

// ---- Choosing the main folder ------------------------------------------------

static struct { char path[PATH_CAP_MAX]; unsigned cursor; } picker;

void picker_open(void) {
    snprintf(picker.path, sizeof(picker.path), "%s", hal_sd_root());
    picker.cursor = 0;
    ui_open(&picker_screen);
}

static void picker_show(void) {
    library_open(picker.path, LIST_FOLDERS, NULL);
    if (picker.cursor >= library_count()) picker.cursor = 0;
}

static void picker_hide(void) { library_close(); }

static void picker_prepare(void) {
    const unsigned first = first_row(picker.cursor, library_count(), ROWS);
    for (unsigned i = first; i < first + ROWS && i < library_count(); i++) library_look_up(library_entry(i), false);
}

static void picker_draw(const colors_t *c) {
    const unsigned count = library_count(), first = first_row(picker.cursor, count, ROWS);
    char title[PATH_CAP_MAX + 32], right[24];
    snprintf(title, sizeof(title), "Choose: SD card%s", relative_path(picker.path));
    snprintf(right, sizeof(right), "%u", count);
    draw_header(title, right, c);
    if (!count) gfx_text(LIST_LEFT, 44, "No folders here.", c->ink, 100);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        const entry_t *entry = library_entry(i);
        snprintf(right, sizeof(right), entry->books == 1 ? "1 EPUB" : "%d EPUBs", entry->books < 0 ? 0 : entry->books);
        draw_row(i - first, i == picker.cursor, ICON_FOLDER, entry->name, right, c);
    }
    draw_hint(count ? "Enter use  Right look inside" : "Left up  Esc cancel", c);
}

static void picker_key(hal_key_t key) {
    char path[PATH_CAP_MAX];
    if (key.code == KEY_BACK) return ui_back();
    ui.dirty = true;
    if (key.code == KEY_LEFT) {
        if (!relative_path(picker.path)[0]) return;
        strcpy(path, picker.path);
        path_parent(picker.path);
        picker_show();
        const int found = library_find(path_name(path));
        picker.cursor = found < 0 ? 0 : found;
        return;
    }
    if (!library_count()) return;
    if (key.code == KEY_ENTER || key.code == KEY_RIGHT) {
        if (!path_join(path, picker.path, library_entry(picker.cursor)->name)) return;
        if (key.code == KEY_ENTER) return books_chosen(path);
        strcpy(picker.path, path);
        picker.cursor = 0;
        picker_show();
    } else picker.cursor = moved_cursor(picker.cursor, library_count(), key.code, 1);
}

const screen_t browse_screen = {.show = browse_show, .hide = browse_hide, .prepare = browse_prepare,
                                .draw = browse_draw, .key = browse_key, .idle = browse_idle};
const screen_t edit_screen = {.show = edit_show, .draw = edit_draw, .key = edit_key};
const screen_t move_screen = {.show = move_show, .hide = move_hide, .draw = move_draw, .key = move_key};
const screen_t picker_screen = {.show = picker_show, .hide = picker_hide, .prepare = picker_prepare,
                                .draw = picker_draw, .key = picker_key};
