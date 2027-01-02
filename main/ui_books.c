// The main books folder: choosing it, its menu, categories and the folder tips.
#include "order.h"
#include "screens.h"
#include <string.h>
#include <sys/stat.h>

// ---- Paths -------------------------------------------------------------------

void card_path(char out[PATH_CAP_MAX], const char *relative) {
    snprintf(out, PATH_CAP_MAX, "%s%s", hal_sd_root(), relative);
}

const char *relative_path(const char *path) { return path + strlen(hal_sd_root()); }
void books_path(char out[PATH_CAP_MAX]) { card_path(out, ui.settings.books); }

static void replace_prefix(char *path, size_t size, const char *from, const char *to) {
    const size_t n = strlen(from);
    if (strncmp(path, from, n) || (path[n] && path[n] != '/')) return;
    char moved[PATH_CAP_MAX];
    snprintf(moved, sizeof(moved), "%s%s", to, path + n);
    snprintf(path, size, "%s", moved);
}

void folder_moved(const char *from, const char *to) {
    from = relative_path(from);
    to = relative_path(to);
    stats_moved(from, to);
    order_moved(from, to);
    replace_prefix(ui.settings.last, sizeof(ui.settings.last), from, to);
    ui_stats_changed();
    ui_settings_changed();
    ui_save();
}

// ---- Choosing the main folder ------------------------------------------------

// Books read with an earlier version have a saved place but no record yet.
static void adopt(const char *path, uint32_t size) {
    const int permille = store_progress(path_name(path), size);
    if (permille < 0 || stats_find(relative_path(path), size)) return;
    stat_t *stat = stats_record(relative_path(path), size);
    if (!stat) return;
    stat->permille = permille;
    stat->done = permille >= DONE_PERMILLE;
    if (permille) stats_opened(stat);
}

void books_chosen(const char *path) {
    ui_busy("Looking for your books...");
    if (strcmp(ui.settings.books, relative_path(path))) ui.settings.categories = 0;      // they were folders of the old one
    snprintf(ui.settings.books, sizeof(ui.settings.books), "%s", relative_path(path));
    library_visit(path, 3, adopt);
    stat_t *last = stats_find_path(ui.settings.last);
    if (last) stats_opened(last);               // the book being read stays first
    ui_stats_changed();
    ui_settings_changed();
    ui_save();
    ui_home();
    ui_open(&books_screen);
}

static void create_main(const char *name) {
    char path[PATH_CAP_MAX];
    path_join(path, hal_sd_root(), name);
    if (!path_exists(path) && mkdir(path, 0775)) return ui_toast("Could not create the folder");
    books_chosen(path);
}

static struct { char found[PATH_CAP_MAX]; unsigned books, cursor; } welcome;

static void welcome_show(void) {
    static const char *const usual[] = {"Books", "ebooks", "epubs", "epub"};
    welcome.found[0] = 0;
    for (unsigned i = 0; i < COUNT(usual) && !welcome.found[0]; i++) {
        path_join(welcome.found, hal_sd_root(), usual[i]);
        welcome.books = library_books(welcome.found, 2);
        if (!welcome.books) welcome.found[0] = 0;
    }
}

static void welcome_draw(const colors_t *c) {
    draw_header("Welcome", NULL, c);
    gfx_text(LIST_LEFT, 18, "Where are your EPUBs?", c->ink, 100);
    gfx_text(LIST_LEFT, 32, "Pick one folder for all your books.", c->muted, 100);
    unsigned row = 2;
    char text[80], right[24];
    if (welcome.found[0]) {
        snprintf(text, sizeof(text), "Use \"%s\"", path_name(welcome.found));
        snprintf(right, sizeof(right), "%u EPUBs", welcome.books);
        draw_row(row, row - 2 == welcome.cursor, ICON_BOOKS, text, right, c);
        row++;
    }
    static const struct { icon_t icon; const char *label; } items[] = {
        {ICON_FOLDER, "Choose a folder on the card"}, {ICON_ADD, "Create a new folder"}, {ICON_HELP, "Tips for organising books"}};
    for (unsigned i = 0; i < COUNT(items); i++, row++)
        draw_row(row, row - 2 == welcome.cursor, items[i].icon, items[i].label, "", c);
    draw_hint("Up/Down move  Enter select", c);
}

static void welcome_key(hal_key_t key) {
    const unsigned extra = welcome.found[0] != 0;
    if (key.code == KEY_BACK) return ui_back();
    if (key.code != KEY_ENTER) {
        welcome.cursor = moved_cursor(welcome.cursor, 3 + extra, key.code, 1);
        return;
    }
    if (extra && !welcome.cursor) return books_chosen(welcome.found);
    switch (welcome.cursor - extra) {
        case 0: picker_open(); break;
        case 1: ask_name("New folder", "Books", "Made on the SD card. Any name works.", create_main); break;
        default: ui_open(&tips_screen);
    }
}

// ---- Books -------------------------------------------------------------------

typedef enum { BOOKS_ALL, BOOKS_CATEGORIES, BOOKS_ADD, BOOKS_EDIT, BOOKS_CHANGE, BOOKS_WIFI, BOOKS_ITEMS } books_item_t;
static struct { unsigned cursor, count; bool missing; } books;

static void books_show(void) {
    char path[PATH_CAP_MAX];
    books_path(path);
    books.missing = !ui.settings.books[0] || !path_exists(path);
    books.count = books.missing ? 0 : library_books(path, 3);
}

static void books_draw(const colors_t *c) {
    static const struct { icon_t icon; const char *label; } items[BOOKS_ITEMS] = {
        {ICON_BOOKS, "All books"}, {ICON_TAG, "Categories"}, {ICON_ADD, "Add folder"},
        {ICON_EDIT, "Edit folder"}, {ICON_HOME_FOLDER, "Main folder"}, {ICON_WIFI, "Upload"}};
    char title[PATH_CAP_MAX + 16];
    snprintf(title, sizeof(title), "Books: SD card%s", ui.settings.books);
    draw_header(ui.settings.books[0] ? title : "Books", NULL, c);
    for (unsigned i = 0; i < BOOKS_ITEMS; i++) {
        const int x = 6 + i % 3 * 77, y = 18 + i / 3 * 51;
        const bool selected = i == books.cursor;
        char number[8] = "";
        if (i == BOOKS_ALL) snprintf(number, sizeof(number), "%u", books.count);
        if (i == BOOKS_CATEGORIES) snprintf(number, sizeof(number), "%u", ui.settings.categories);
        draw_button(x, y, 74, 49, items[i].icon, 2, items[i].label, NULL, selected, c);
        draw_right(x + 70, y + 4, number, selected ? c->ink : c->muted);
    }
    draw_hint("Arrows move  Enter open  Esc home", c);
}

static void add_folder(const char *name) {
    char root[PATH_CAP_MAX], path[PATH_CAP_MAX];
    books_path(root);
    if (!path_join(path, root, name)) return ui_toast("That path is too long");
    if (path_exists(path)) return ui_toast("That folder already exists");
    if (mkdir(path, 0775)) return ui_toast("Could not create the folder");
    ui_toast("Folder added");
}

static void books_key(hal_key_t key) {
    if (key.code == KEY_BACK) return ui_home();
    if (key.ch == 'w') return share_open();
    if (key.code != KEY_ENTER) {
        books.cursor = moved_in_grid(books.cursor, BOOKS_ITEMS, 3, key.code);
        return;
    }
    if (books.missing || books.cursor == BOOKS_CHANGE) return ui_open(&welcome_screen);
    char path[PATH_CAP_MAX];
    books_path(path);
    switch ((books_item_t)books.cursor) {
        case BOOKS_ALL: browse_open(path, NULL, false); break;
        case BOOKS_CATEGORIES: ui_open(&categories_screen); break;
        case BOOKS_WIFI: share_open(); break;
        case BOOKS_ADD: ask_name("Add folder", "", "For a series, or a book of its own.", add_folder); break;
        default: browse_edit();
    }
}

// ---- Categories --------------------------------------------------------------

static struct { unsigned cursor, counts[MAX_CATEGORIES + 1]; } categories;      // the last count: not sorted

static void category_path(char out[PATH_CAP_MAX], unsigned index) {
    char root[PATH_CAP_MAX];
    books_path(root);
    path_join(out, root, ui.settings.category[index]);
}

static void categories_show(void) {
    char path[PATH_CAP_MAX];
    settings_t *s = &ui.settings;
    books_path(path);
    if (!path_exists(path)) return;
    unsigned sorted = 0;
    const unsigned total = library_books(path, 3);
    for (unsigned i = 0; i < s->categories;) {
        category_path(path, i);
        if (path_exists(path)) {
            categories.counts[i] = library_books(path, 2);
            sorted += categories.counts[i++];
            continue;
        }
        s->categories--;                            // deleted on a PC
        memmove(s->category[i], s->category[i + 1], (s->categories - i) * FOLDER_NAME);
        ui_settings_changed();
    }
    categories.counts[s->categories] = total > sorted ? total - sorted : 0;
    if (categories.cursor > s->categories + 1u) categories.cursor = 0;
}

static void categories_draw(const colors_t *c) {
    const unsigned n = ui.settings.categories, count = n + 2, first = first_row(categories.cursor, count, ROWS);
    char right[16];
    snprintf(right, sizeof(right), "%u", n);
    draw_header("Categories", right, c);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        snprintf(right, sizeof(right), "%u", i <= n ? categories.counts[i] : 0);
        if (i < n) draw_row(i - first, i == categories.cursor, ICON_TAG, ui.settings.category[i], right, c);
        else if (i == n) draw_row(i - first, i == categories.cursor, ICON_FOLDER, "Not sorted", right, c);
        else draw_row(i - first, i == categories.cursor, ICON_ADD, "New category", "", c);
    }
    draw_hint(categories.cursor < n ? "Enter open  Tab rename/delete" : "Enter open  Esc back", c);
}

static void add_category(const char *name) {
    char root[PATH_CAP_MAX], path[PATH_CAP_MAX];
    settings_t *s = &ui.settings;
    books_path(root);
    if (store_category(s, name) >= 0) return ui_toast("That category already exists");
    if (s->categories == MAX_CATEGORIES) return ui_toast("All 16 categories are used");
    if (!path_join(path, root, name)) return ui_toast("That path is too long");
    if (!path_exists(path) && mkdir(path, 0775)) return ui_toast("Could not create the folder");
    strcpy(s->category[s->categories++], name);
    ui_settings_changed();
    ui_save();
    ui_toast("Category added");
    if (ui_screen()->show) ui_screen()->show();
}

void category_ask(void) { ask_name("New category", "", "Like Fiction, Sci-Fi or Romance.", add_category); }

static void categories_key(hal_key_t key) {
    const unsigned n = ui.settings.categories;
    char path[PATH_CAP_MAX];
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_ENTER && categories.cursor == n) {
        books_path(path);
        browse_open(path, "Not sorted", true);
    } else if (key.code == KEY_ENTER && categories.cursor > n) category_ask();
    else if ((key.code == KEY_ENTER || key.code == KEY_TAB) && categories.cursor < n) {
        category_path(path, categories.cursor);
        if (key.code == KEY_TAB) edit_open(path);
        else browse_open(path, NULL, false);
    } else categories.cursor = moved_cursor(categories.cursor, n + 2, key.code, ROWS);
}

// ---- Tips --------------------------------------------------------------------

static unsigned tips_page;

static void tips_show(void) { tips_page = 0; }

static void tips_draw(const colors_t *c) {
    static const struct { uint8_t depth, icon; const char *name, *note; } tree[] = {
        {0, ICON_FOLDER, "Books", "your main folder"}, {1, ICON_BOOK, "Dracula.epub", "single book"},
        {1, ICON_FOLDER, "Emma", "book in a folder"}, {1, ICON_SERIES, "Oz", "a series"},
        {2, ICON_BOOK, "Oz 01.epub", ""}, {2, ICON_BOOK, "Oz 02.epub", ""}, {1, ICON_TAG, "Sci-Fi", "a category"}};
    static const char *const notes[] = {
        "Keep each series in one folder.", "Press O to put it in your order.",
        "A category can hold series too.", "Press Tab on a book to move it.",
        "Moving a book keeps your place;", "renaming its file does not."};
    draw_header("Folder tips", tips_page ? "2 of 2" : "1 of 2", c);
    for (unsigned i = 0; !tips_page && i < COUNT(tree); i++) {
        const int x = LIST_LEFT + tree[i].depth * 14, y = LIST_TOP + i * 14;
        gfx_icon(x, y, tree[i].icon, 1, c->ink);
        gfx_text(x + ICON_GAP, y, tree[i].name, c->ink, 100);
        draw_right(LIST_RIGHT, y, tree[i].note, c->muted);
    }
    for (unsigned i = 0; tips_page && i < COUNT(notes); i++) gfx_text(LIST_LEFT, 20 + i * 16, notes[i], c->ink, 100);
    draw_hint(tips_page ? "Only tips: any layout works" : "Right more  Esc back", c);
}

static void tips_key(hal_key_t key) {
    ui.dirty = true;
    if (key.code == KEY_LEFT && tips_page) tips_page = 0;
    else if (!tips_page && (key.code == KEY_RIGHT || key.code == KEY_ENTER)) tips_page = 1;
    else if (key.code == KEY_BACK || key.code == KEY_ENTER) ui_back();
}

const screen_t welcome_screen = {.show = welcome_show, .draw = welcome_draw, .key = welcome_key};
const screen_t books_screen = {.show = books_show, .draw = books_draw, .key = books_key};
const screen_t categories_screen = {.show = categories_show, .draw = categories_draw, .key = categories_key};
const screen_t tips_screen = {.show = tips_show, .draw = tips_draw, .key = tips_key};
