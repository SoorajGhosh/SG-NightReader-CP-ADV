#include "ui.h"
#include "book.h"
#include "gfx.h"
#include "hal.h"
#include "library.h"
#include "store.h"
#include "utf8.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum {
    ROWS = 7, ROW_H = 15, LIST_TOP = 17, HINT_Y = 122, LIST_RIGHT = LCD_W - 8,
    SAVE_DELAY_MS = 3000, TOAST_MS = 1300, BATTERY_MS = 30000
};

typedef enum { LIBRARY, READING, MENU, MARKS } screen_t;
typedef enum {
    ITEM_MARKS, ITEM_TOGGLE_MARK, ITEM_PERCENT, ITEM_SECTION, ITEM_BRIGHTNESS, ITEM_THEME,
    ITEM_TEXT, ITEM_SCREEN_OFF, ITEM_CLOSE, ITEM_COUNT
} item_t;

typedef struct { const char *name; uint8_t paper[3], ink[3], muted[3], select[3]; bool dark; } theme_t;
static const theme_t themes[] = {
    {"Amber", {0, 0, 0}, {200, 130, 50}, {110, 72, 30}, {52, 32, 10}, true},
    {"Grey",  {0, 0, 0}, {170, 170, 170}, {96, 96, 96}, {44, 44, 44}, true},
    {"Red",   {0, 0, 0}, {190, 40, 24}, {110, 26, 16}, {52, 12, 8}, true},
    {"Paper", {242, 234, 213}, {37, 35, 31}, {110, 96, 76}, {214, 200, 168}, false},
};
static const uint8_t text_sizes[] = {100, 125, 150, 200};
static const uint8_t screen_off_minutes[] = {1, 2, 5, 10, 0};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static struct {
    screen_t screen;
    settings_t settings;
    book_state_t *state;                    // NULL unless a book is open
    uint16_t *strip, *image;
    bool dirty, unsaved, settings_unsaved, asleep, sd_ok, has_return;
    int64_t touched, changed, toast_until, battery_read;
    int battery;
    unsigned cursor, menu_cursor, mark_cursor;
    unsigned jump_percent, jump_section;
    place_t return_to;                      // where the last jump started
    char toast[48];
} ui;

// ---- Colours and brightness ------------------------------------------------

typedef struct { uint16_t paper, ink, muted, select; } colors_t;

static unsigned pixel_percent(void) {
    // The backlight has a floor, so the pixels carry the first few steps.
    static const uint8_t scale[] = {100, 30, 45, 60, 80};
    return ui.settings.brightness < COUNT(scale) ? scale[ui.settings.brightness] : 100;
}

static uint16_t dimmed(const uint8_t rgb[3]) {
    const unsigned percent = pixel_percent();
    return gfx_rgb(rgb[0] * percent / 100, rgb[1] * percent / 100, rgb[2] * percent / 100);
}

static colors_t colors(void) {
    const theme_t *t = &themes[ui.settings.theme];
    return (colors_t){dimmed(t->paper), dimmed(t->ink), dimmed(t->muted), dimmed(t->select)};
}

static void toast(const char *text) {
    snprintf(ui.toast, sizeof(ui.toast), "%s", text);
    ui.toast_until = hal_ms() + TOAST_MS;
    ui.dirty = true;
}

static void settings_changed(void) {
    ui.settings_unsaved = ui.dirty = true;
    ui.changed = hal_ms();
}

static void change_brightness(int step) {
    const int level = ui.settings.brightness + step;
    if (level >= 1 && level <= BRIGHTNESS_LEVELS) ui.settings.brightness = level;
    hal_backlight(ui.settings.brightness);
    settings_changed();
    free(ui.image);                                     // it was dimmed for the old level
    ui.image = NULL;
    char text[32];
    snprintf(text, sizeof(text), "Brightness %u / %u", ui.settings.brightness, BRIGHTNESS_LEVELS);
    toast(text);
}

static void change_theme(int step) {
    ui.settings.theme = (ui.settings.theme + step + COUNT(themes)) % COUNT(themes);
    settings_changed();
    toast(themes[ui.settings.theme].name);
}

// ---- Place in the book -----------------------------------------------------

static uint64_t total_size(void) {
    uint64_t total = 0;
    for (unsigned i = 0; i < ui.state->sections && i < MAX_SECTIONS; i++) total += ui.state->sizes[i];
    return total ? total : 1;
}

static unsigned permille(void) {
    uint64_t before = book_page()->byte;
    for (unsigned i = 0; i < book_current_section() && i < MAX_SECTIONS; i++) before += ui.state->sizes[i];
    const unsigned value = before * 1000 / total_size();
    return value > 1000 ? 1000 : value;
}

static mark_t mark_here(void) {
    const page_t *page = book_page();
    mark_t mark = {.section = book_current_section(), .offset = page->offset, .permille = permille()};
    for (unsigned i = 0; i < page->lines && !mark.text[0]; i++) {
        size_t n = strlen(page->line[i].text);
        if (n > MARK_TEXT - 1) n = MARK_TEXT - 1;
        while (n && utf8_is_cont(page->line[i].text[n])) n--;
        memcpy(mark.text, page->line[i].text, n);
    }
    if (!mark.text[0]) strcpy(mark.text, "(picture)");
    return mark;
}

// Bookmarks follow the text, not the page number, so they survive a new text size.
static int mark_on_page(void) {
    const page_t *page = book_page();
    for (unsigned i = 0; i < ui.state->mark_count; i++) {
        const mark_t *mark = &ui.state->marks[i];
        if (mark->section == book_current_section() && mark->offset >= page->offset &&
            mark->offset < book_page_end()) return i;
    }
    return -1;
}

static void moved(void) {
    free(ui.image);
    ui.image = NULL;
    ui.state->last = mark_here();
    ui.unsaved = ui.dirty = true;
    ui.changed = hal_ms();
}

static void save_all(void) {
    bool ok = true;
    if (ui.unsaved && ui.state) ok = store_save_book(ui.state);
    if (ui.settings_unsaved) ok = store_save_settings(&ui.settings) && ok;
    ui.unsaved = ui.settings_unsaved = false;
    if (!ok) toast("Could not save to SD card");
}

static void remove_mark(unsigned index) {
    ui.state->mark_count--;
    memmove(&ui.state->marks[index], &ui.state->marks[index + 1],
            (ui.state->mark_count - index) * sizeof(mark_t));
    ui.unsaved = ui.dirty = true;
    ui.changed = hal_ms();
}

static void toggle_mark(void) {
    const int existing = mark_on_page();
    if (existing >= 0) {
        remove_mark(existing);
        toast("Bookmark removed");
        return;
    }
    if (ui.state->mark_count == MAX_MARKS) {
        toast("All 50 bookmarks are used");
        return;
    }
    const mark_t mark = mark_here();
    unsigned at = ui.state->mark_count++;
    for (; at && (ui.state->marks[at - 1].section > mark.section ||
                  (ui.state->marks[at - 1].section == mark.section &&
                   ui.state->marks[at - 1].offset > mark.offset)); at--)
        ui.state->marks[at] = ui.state->marks[at - 1];
    ui.state->marks[at] = mark;
    ui.unsaved = true;
    ui.changed = hal_ms();
    toast("Bookmark added");
}

// ---- Drawing ---------------------------------------------------------------

static void draw_right(int right, int y, const char *text, uint16_t color) {
    gfx_text(right - gfx_width(text, strlen(text), 100), y, text, color, 100);
}

// Long names keep their ending when it carries a volume number.
static void shorten(char out[160], const char *name, int width) {
    const size_t n = strlen(name);
    const size_t tail = n > 10 && strpbrk(name + n - 10, "0123456789") ? 10 : 0;
    gfx_ellipsis(out, 160, name, width, tail);
}

static void draw_header(const char *title, const char *right, colors_t c) {
    char text[160];
    shorten(text, title, LCD_W - 24 - gfx_width(right, strlen(right), 100));
    gfx_text(PAGE_MARGIN, 1, text, c.muted, 100);
    draw_right(LIST_RIGHT, 1, right, c.muted);
    gfx_fill(PAGE_MARGIN, 14, LCD_W - 2 * PAGE_MARGIN, 1, c.select);
}

static unsigned first_row(unsigned cursor, unsigned count) {
    if (count <= ROWS || cursor < ROWS / 2) return 0;
    return cursor - ROWS / 2 > count - ROWS ? count - ROWS : cursor - ROWS / 2;
}

static void draw_row(unsigned row, bool selected, const char *left, const char *right, colors_t c) {
    const int y = LIST_TOP + row * ROW_H;
    char text[160];
    if (selected) gfx_fill(3, y - 1, LCD_W - 6, ROW_H - 1, c.select);
    shorten(text, left, LIST_RIGHT - 16 - gfx_width(right, strlen(right), 100));
    gfx_text(PAGE_MARGIN + 2, y, text, c.ink, 100);
    draw_right(LIST_RIGHT, y, right, c.muted);
}

static bool has_continue(void) { return ui.settings.last_path[0]; }

static void battery_text(char out[16]) {
    if (ui.battery < 0) out[0] = 0;
    else snprintf(out, 16, "%d%%", ui.battery);
}

static void draw_library(colors_t c) {
    char battery[16];
    battery_text(battery);
    const char *folder = library_path() + strlen(hal_sd_root());
    draw_header(*folder ? folder + 1 : "SD card", battery, c);
    if (!ui.sd_ok) {
        gfx_text(PAGE_MARGIN + 2, 40, "No SD card found.", c.ink, 100);
        gfx_text(PAGE_MARGIN + 2, 56, "Insert it and press Enter.", c.ink, 100);
        return;
    }
    const unsigned extra = has_continue(), count = library_count() + extra;
    const unsigned first = first_row(ui.cursor, count);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        if (extra && !i) {
            char title[120];
            snprintf(title, sizeof(title), "\xe2\x86\x92 %s", ui.settings.last_title);
            draw_row(0, ui.cursor == 0, title, "Continue", c);
            continue;
        }
        const entry_t *entry = library_entry(i - extra);
        char name[256], right[16] = "";
        size_t n = strlen(entry->name) - (entry->folder ? 0 : 5);       // drop ".epub"
        if (n > sizeof(name) - 2) n = sizeof(name) - 2;
        snprintf(name, sizeof(name), "%.*s%s", (int)n, entry->name, entry->folder ? "/" : "");
        if (entry->progress >= 0) snprintf(right, sizeof(right), "%d%%", (entry->progress + 5) / 10);
        draw_row(i - first, i == ui.cursor, name, right, c);
    }
    if (!library_count()) gfx_text(PAGE_MARGIN + 2, 56, "No EPUBs or folders here.", c.ink, 100);
    gfx_text(PAGE_MARGIN + 2, HINT_Y, "Enter open  Esc up  -/= light", c.muted, 100);
}

static void draw_page(colors_t c) {
    const page_t *page = book_page();
    const unsigned height = book_line_height(), size = text_sizes[ui.settings.text_size];
    for (unsigned i = 0; i < page->lines; i++)
        if (page->line[i].text[0])
            gfx_text(page->line[i].x, PAGE_TOP + i * height, page->line[i].text, c.ink, size);
    if (page->image) {
        const int x = (LCD_W - page->image_w) / 2;
        const int y = PAGE_TOP + page->image_line * height + (page->image_lines * height - page->image_h) / 2;
        if (ui.image) gfx_image(x, y, page->image_w, page->image_h, ui.image);
        else gfx_text(LCD_W / 2 - 27, y + page->image_h / 2 - 6, "(picture)", c.muted, 100);
    }

    char right[32], battery[16], title[160];
    battery_text(battery);
    const unsigned done = permille();
    snprintf(right, sizeof(right), "%u.%u%%  %s", done / 10, done % 10, battery);
    gfx_fill(PAGE_MARGIN, 119, PAGE_WIDTH, 1, c.select);
    gfx_fill(PAGE_MARGIN, 119, PAGE_WIDTH * done / 1000, 1, c.muted);
    const bool marked = mark_on_page() >= 0;
    if (marked) gfx_text(PAGE_MARGIN - 2, HINT_Y, "\xe2\x98\x85", c.ink, 100);
    shorten(title, ui.settings.last_title, PAGE_WIDTH - 28 - gfx_width(right, strlen(right), 100));
    gfx_text(PAGE_MARGIN + (marked ? 12 : 0), HINT_Y, title, c.muted, 100);
    draw_right(LCD_W - PAGE_MARGIN, HINT_Y, right, c.muted);
}

static const char *item_text(item_t item, char value[24]) {
    value[0] = 0;
    switch (item) {
        case ITEM_MARKS: snprintf(value, 24, "%u", ui.state->mark_count); return "Bookmarks";
        case ITEM_TOGGLE_MARK: return mark_on_page() >= 0 ? "Remove this bookmark" : "Bookmark this page";
        case ITEM_PERCENT: snprintf(value, 24, "< %u%% >", ui.jump_percent); return "Jump to";
        case ITEM_SECTION: snprintf(value, 24, "< %u of %u >", ui.jump_section + 1, book_sections()); return "Section";
        case ITEM_BRIGHTNESS: snprintf(value, 24, "< %u >", ui.settings.brightness); return "Brightness";
        case ITEM_THEME: snprintf(value, 24, "< %s >", themes[ui.settings.theme].name); return "Colours";
        case ITEM_TEXT: snprintf(value, 24, "< %u%% >", text_sizes[ui.settings.text_size]); return "Text size";
        case ITEM_SCREEN_OFF: {
            const unsigned minutes = screen_off_minutes[ui.settings.screen_off];
            if (minutes) snprintf(value, 24, "< %u min >", minutes);
            else strcpy(value, "< never >");
            return "Screen off after";
        }
        default: return "Close book";
    }
}

static void draw_menu(colors_t c) {
    char right[16];
    snprintf(right, sizeof(right), "%u%%", (permille() + 5) / 10);
    draw_header(ui.settings.last_title, right, c);
    const unsigned first = first_row(ui.menu_cursor, ITEM_COUNT);
    for (unsigned i = first; i < first + ROWS; i++) {
        char value[24];
        const char *label = item_text(i, value);
        draw_row(i - first, i == ui.menu_cursor, label, value, c);
    }
    const bool jump = ui.menu_cursor == ITEM_PERCENT || ui.menu_cursor == ITEM_SECTION;
    gfx_text(PAGE_MARGIN + 2, HINT_Y, jump ? "Left/Right choose  Enter go" : "Left/Right change  Esc back", c.muted, 100);
}

static void draw_marks(colors_t c) {
    char right[16];
    snprintf(right, sizeof(right), "%u", ui.state->mark_count);
    draw_header("Bookmarks", right, c);
    if (!ui.state->mark_count) {
        gfx_text(PAGE_MARGIN + 2, 40, "None yet.", c.ink, 100);
        gfx_text(PAGE_MARGIN + 2, 56, "Press B while reading to add one.", c.ink, 100);
    }
    const unsigned first = first_row(ui.mark_cursor, ui.state->mark_count);
    for (unsigned i = first; i < ui.state->mark_count && i < first + ROWS; i++) {
        snprintf(right, sizeof(right), "%u%%", (ui.state->marks[i].permille + 5) / 10);
        draw_row(i - first, i == ui.mark_cursor, ui.state->marks[i].text, right, c);
    }
    gfx_text(PAGE_MARGIN + 2, HINT_Y, "Enter go  Del remove  Esc back", c.muted, 100);
}

static void draw(void) {
    const colors_t c = colors();
    for (int y = 0; y < LCD_H; y += STRIP_H) {
        gfx_begin(ui.strip, y, STRIP_H, c.paper);
        switch (ui.screen) {
            case LIBRARY: draw_library(c); break;
            case READING: draw_page(c); break;
            case MENU: draw_menu(c); break;
            case MARKS: draw_marks(c); break;
        }
        if (ui.toast_until) {
            const int width = gfx_width(ui.toast, strlen(ui.toast), 100) + 16, x = (LCD_W - width) / 2;
            gfx_fill(x - 1, 55, width + 2, 22, c.muted);
            gfx_fill(x, 56, width, 20, c.paper);
            gfx_text(x + 8, 60, ui.toast, c.ink, 100);
        }
        hal_present(y, STRIP_H, ui.strip);
    }
}

// A one-line message drawn at once, for work that blocks.
static void busy(const char *text) {
    hal_trace(text);
    toast(text);
    draw();
    ui.toast_until = 0;
}

// Pictures arrive after their page, dimmed on dark themes so they do not glare.
static void load_image(void) {
    const page_t *page = book_page();
    if (!page->image || ui.image) return;
    hal_trace("picture");
    ui.image = book_image();
    hal_trace("reading");
    if (!ui.image) return;
    const unsigned percent = (themes[ui.settings.theme].dark ? 60 : 100) * pixel_percent() / 100;
    for (unsigned i = 0; percent < 100 && i < (unsigned)page->image_w * page->image_h; i++) {
        const uint16_t p = ui.image[i];
        ui.image[i] = (p >> 11) * percent / 100 << 11 | (p >> 5 & 63) * percent / 100 << 5 | (p & 31) * percent / 100;
    }
    ui.dirty = true;
}

// ---- Opening and closing ---------------------------------------------------

static void look_up_progress(void) {
    const unsigned extra = has_continue(), first = first_row(ui.cursor, library_count() + extra);
    for (unsigned i = first; i < first + ROWS; i++) {
        if (i < extra || i - extra >= library_count()) continue;
        entry_t *entry = library_entry(i - extra);
        if (entry->progress == -2) entry->progress = entry->folder ? -1 : store_progress(entry->name, entry->size);
    }
}

static void show_library(const char *path, const char *select) {
    ui.screen = LIBRARY;
    ui.cursor = 0;
    ui.dirty = true;
    ui.sd_ok = hal_sd_mount() && (library_open(path) || library_open(hal_sd_root()));
    if (!ui.sd_ok) {
        hal_sd_unmount();
        return;
    }
    const int found = select ? library_find(select) : -1;
    if (found >= 0) ui.cursor = found + has_continue();
}

static void show_folder_of(const char *path) {
    char folder[PATH_CAP_MAX];
    snprintf(folder, sizeof(folder), "%s", path);
    char *slash = strrchr(folder, '/');
    const size_t root = strlen(hal_sd_root());
    if (!slash || slash < folder + root) show_library(hal_sd_root(), NULL);
    else {
        *slash = 0;
        show_library(folder, slash + 1);
    }
}

static void close_book(void) {
    char path[PATH_CAP_MAX];
    snprintf(path, sizeof(path), "%s", ui.settings.last_path);
    save_all();
    book_close();
    free(ui.image);
    free(ui.state);
    ui.image = NULL;
    ui.state = NULL;
    show_folder_of(path);
}

static void card_failed(void) {
    ui.unsaved = false;
    close_book();
    hal_sd_unmount();
    library_close();
    ui.sd_ok = false;
}

static const char *problem(epub_result_t why) {
    switch (why) {
        case EPUB_UNSUPPORTED: return "This EPUB is not supported";
        case EPUB_MEMORY: return "Not enough memory";
        case EPUB_IO: return "Could not read the SD card";
        default: return "This EPUB is damaged";
    }
}

static void measuring(unsigned done, unsigned total) {
    if (done % 4) return;
    char text[40];
    snprintf(text, sizeof(text), "Preparing book %u%%", done * 100 / total);
    busy(text);
}

static void open_book(const char *path) {
    const char *name = strrchr(path, '/');
    struct stat info;
    if (!name || stat(path, &info)) {
        toast("Book not found");
        return;
    }
    busy("Opening...");
    char kept[PATH_CAP_MAX];
    snprintf(kept, sizeof(kept), "%s", path);
    library_close();                                    // its memory is better spent on the book
    const epub_result_t result = book_open(kept);
    ui.state = result == EPUB_OK ? calloc(1, sizeof(*ui.state)) : NULL;
    if (!ui.state) {
        book_close();
        show_folder_of(kept);
        toast(problem(result == EPUB_OK ? EPUB_MEMORY : result));
        return;
    }
    name = strrchr(kept, '/') + 1;
    store_select(name, info.st_size);
    const bool known = store_load_book(ui.state) && ui.state->sections == book_sections();
    if (!known) {
        memset(ui.state, 0, sizeof(*ui.state));
        ui.state->sections = book_sections();
        book_measure(ui.state->sizes, measuring);
    }
    // The file name, not the EPUB's title: volumes of a series often share one title.
    snprintf(ui.settings.last_title, sizeof(ui.settings.last_title), "%.*s", (int)strlen(name) - 5, name);
    snprintf(ui.settings.last_path, sizeof(ui.settings.last_path), "%s", kept);
    settings_changed();
    ui.has_return = false;
    if (!book_goto((place_t){ui.state->last.section, ui.state->last.offset})) {
        const epub_result_t why = book_error();
        close_book();
        toast(problem(why));
        return;
    }
    ui.screen = READING;
    ui.toast_until = 0;
    moved();
}

// ---- Keys ------------------------------------------------------------------

static void after_move(bool ok) {
    if (ok) moved();
    else if (book_error() == EPUB_IO) card_failed();
    else if (book_error() == EPUB_OK) toast("End of the book");
    else toast(problem(book_error()));
}

static void jump(place_t to) {
    ui.return_to = (place_t){book_current_section(), book_page()->offset};
    ui.has_return = true;
    ui.screen = READING;
    busy("Opening...");
    after_move(book_goto(to));
}

static void jump_to_percent(unsigned percent) {
    uint64_t target = total_size() * percent / 100;
    unsigned section = 0;
    while (section + 1u < ui.state->sections && section + 1 < MAX_SECTIONS && target >= ui.state->sizes[section])
        target -= ui.state->sizes[section++];
    ui.return_to = (place_t){book_current_section(), book_page()->offset};
    ui.has_return = true;
    ui.screen = READING;
    busy("Opening...");
    after_move(book_goto_byte(section, target));
}

static void open_menu(void) {
    ui.screen = MENU;
    ui.menu_cursor = 0;
    ui.jump_percent = permille() / 10;
    ui.jump_section = book_current_section();
    ui.dirty = true;
}

static void change_text_size(int step) {
    const int next = ui.settings.text_size + step;
    if (next < 0 || next >= (int)COUNT(text_sizes)) return;
    ui.settings.text_size = next;
    book_set_text_size(text_sizes[next]);
    settings_changed();
    const place_t here = {book_current_section(), book_page()->offset};
    busy("Resizing...");
    const screen_t screen = ui.screen;
    after_move(book_goto(here));
    if (ui.state) ui.screen = screen;
}

static unsigned moved_cursor(unsigned cursor, unsigned count, key_code_t key) {
    int next = cursor;
    if (key == KEY_UP) next--;
    if (key == KEY_DOWN) next++;
    if (key == KEY_LEFT) next -= ROWS;
    if (key == KEY_RIGHT) next += ROWS;
    if (next >= (int)count) next = count - 1;
    ui.dirty = true;
    return next < 0 ? 0 : next;
}

static void library_key(hal_key_t key) {
    if (key.code == KEY_ENTER) {
        if (!ui.sd_ok) {
            store_load_settings(&ui.settings);
            show_library(hal_sd_root(), NULL);
        } else if (has_continue() && !ui.cursor) open_book(ui.settings.last_path);
        else if (ui.cursor - has_continue() < library_count()) {
            const entry_t *entry = library_entry(ui.cursor - has_continue());
            char path[PATH_CAP_MAX];
            if (!library_join(path, entry->name)) return;
            if (entry->folder) show_library(path, NULL);
            else open_book(path);
            if (ui.screen == LIBRARY && has_continue() && library_count() && !ui.cursor) ui.cursor = 1;
        }
    } else if (key.code == KEY_BACK) {
        if (ui.sd_ok && strcmp(library_path(), hal_sd_root())) show_folder_of(library_path());
    } else if (ui.sd_ok) ui.cursor = moved_cursor(ui.cursor, library_count() + has_continue(), key.code);
}

static void reading_key(hal_key_t key) {
    switch (key.code) {
        case KEY_RIGHT: case KEY_DOWN: case KEY_ENTER: after_move(book_next()); break;
        case KEY_LEFT: case KEY_UP:
            if (book_previous()) moved();
            else if (book_error() == EPUB_IO) card_failed();
            break;
        case KEY_TAB: open_menu(); break;
        case KEY_BACK: close_book(); break;
        case KEY_DELETE:
            if (ui.has_return) jump(ui.return_to);
            break;
        default:
            if (key.ch == ' ') after_move(book_next());
            else if (key.ch == 'b') toggle_mark();
            else if (key.ch == 'm') open_menu();
    }
}

static void menu_key(hal_key_t key) {
    const int step = key.code == KEY_LEFT ? -1 : key.code == KEY_RIGHT ? 1 : 0;
    if (key.code == KEY_UP || key.code == KEY_DOWN) {
        ui.menu_cursor = moved_cursor(ui.menu_cursor, ITEM_COUNT, key.code);
        return;
    }
    if (key.code == KEY_BACK || key.code == KEY_TAB) {
        ui.screen = READING;
        ui.dirty = true;
        return;
    }
    if (!step && key.code != KEY_ENTER) return;
    ui.dirty = true;
    switch ((item_t)ui.menu_cursor) {
        case ITEM_MARKS:
            if (step) break;
            ui.screen = MARKS;
            ui.mark_cursor = 0;
            break;
        case ITEM_TOGGLE_MARK: if (!step) toggle_mark(); break;
        case ITEM_PERCENT:
            if (!step) jump_to_percent(ui.jump_percent);
            else if ((int)ui.jump_percent + step >= 0 && ui.jump_percent + step <= 100) ui.jump_percent += step;
            break;
        case ITEM_SECTION:
            if (!step) jump((place_t){ui.jump_section, 0});
            else if ((int)ui.jump_section + step >= 0 && ui.jump_section + step < book_sections()) ui.jump_section += step;
            break;
        case ITEM_BRIGHTNESS: change_brightness(step); ui.toast_until = 0; break;
        case ITEM_THEME:
            change_theme(step ? step : 1);
            ui.toast_until = 0;
            free(ui.image);                             // was dimmed for the old theme
            ui.image = NULL;
            break;
        case ITEM_TEXT: change_text_size(step); break;
        case ITEM_SCREEN_OFF:
            ui.settings.screen_off = (ui.settings.screen_off + step + COUNT(screen_off_minutes)) % COUNT(screen_off_minutes);
            settings_changed();
            break;
        default: if (!step) close_book();
    }
}

static void marks_key(hal_key_t key) {
    if (key.code == KEY_BACK || key.code == KEY_TAB) {
        ui.screen = key.code == KEY_TAB ? READING : MENU;
        ui.dirty = true;
    } else if (!ui.state->mark_count) return;
    else if (key.code == KEY_ENTER) {
        const mark_t *mark = &ui.state->marks[ui.mark_cursor];
        jump((place_t){mark->section, mark->offset});
    } else if (key.code == KEY_DELETE) {
        remove_mark(ui.mark_cursor);
        if (ui.mark_cursor && ui.mark_cursor == ui.state->mark_count) ui.mark_cursor--;
    } else ui.mark_cursor = moved_cursor(ui.mark_cursor, ui.state->mark_count, key.code);
}

static void handle_key(hal_key_t key) {
    if (key.ch == '-') return change_brightness(-1);
    if (key.ch == '=') return change_brightness(1);
    if (key.ch == 'c') {
        free(ui.image);
        ui.image = NULL;
        return change_theme(1);
    }
    switch (ui.screen) {
        case LIBRARY: library_key(key); break;
        case READING: reading_key(key); break;
        case MENU: menu_key(key); break;
        case MARKS: marks_key(key); break;
    }
}

// ---- Main loop -------------------------------------------------------------

void ui_start(void) {
    ui.strip = malloc(LCD_W * STRIP_H * sizeof(*ui.strip));
    ui.battery = hal_battery();
    ui.sd_ok = hal_sd_mount();
    store_load_settings(&ui.settings);
    if (ui.settings.theme >= COUNT(themes)) ui.settings.theme = 0;
    if (ui.settings.text_size >= COUNT(text_sizes)) ui.settings.text_size = 0;
    if (ui.settings.screen_off >= COUNT(screen_off_minutes)) ui.settings.screen_off = 2;
    if (!ui.settings.brightness || ui.settings.brightness > BRIGHTNESS_LEVELS) ui.settings.brightness = 6;
    book_set_text_size(text_sizes[ui.settings.text_size]);
    char ebooks[PATH_CAP_MAX];
    snprintf(ebooks, sizeof(ebooks), "%s/ebooks", hal_sd_root());
    struct stat info;
    if (has_continue()) show_folder_of(ui.settings.last_path);
    else show_library(!stat(ebooks, &info) ? ebooks : hal_sd_root(), NULL);
    ui.cursor = 0;                                      // Enter continues the last book
    hal_backlight(ui.settings.brightness);
    ui.touched = hal_ms();
}

void ui_step(void) {
    hal_key_t key;
    bool pressed = false;
    while (hal_key(&key)) {
        ui.touched = hal_ms();
        pressed = true;
        if (ui.asleep) {                                // the waking key does nothing else
            ui.asleep = false;
            ui.dirty = true;
            hal_backlight(ui.settings.brightness);
        } else handle_key(key);
    }
    const int64_t now = hal_ms();
    const unsigned minutes = screen_off_minutes[ui.settings.screen_off];
    if (!ui.asleep && minutes && now - ui.touched > minutes * 60000) {
        save_all();
        hal_backlight(0);
        ui.asleep = true;
    }
    if (ui.toast_until && now >= ui.toast_until) {
        ui.toast_until = 0;
        ui.dirty = true;
    }
    if (now - ui.battery_read > BATTERY_MS) {
        const int battery = hal_battery();
        ui.battery_read = now;
        if (battery / 5 != ui.battery / 5 || (battery < 0) != (ui.battery < 0)) ui.dirty = true;
        ui.battery = battery;
    }
    if (ui.dirty && !ui.asleep) {
        ui.dirty = false;
        if (ui.screen == LIBRARY && ui.sd_ok) look_up_progress();
        draw();
        if (ui.screen == READING) load_image();
    }
    if ((ui.unsaved || ui.settings_unsaved) && now - ui.changed > SAVE_DELAY_MS) save_all();
    if (!pressed) hal_sleep(ui.asleep ? 60 : 10);
}
