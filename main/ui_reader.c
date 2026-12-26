// The open book: pages, the menu over them, bookmarks.
#include "book.h"
#include "covers.h"
#include "screens.h"
#include "utf8.h"
#include <stdlib.h>
#include <string.h>

enum { SAVE_DELAY_MS = 3000, STATS_DELAY_MS = 120000, AWAY_MS = 180000 };

typedef enum {
    ITEM_MARKS, ITEM_TOGGLE_MARK, ITEM_PERCENT, ITEM_SECTION, ITEM_BRIGHTNESS, ITEM_TEXT, ITEM_CLOSE, ITEM_COUNT
} item_t;

static const uint8_t text_sizes[] = {100, 125, 150, 200};

static struct {
    book_state_t *state;                    // NULL unless a book is open
    stat_t *stat;                           // its record; may be NULL without memory
    uint16_t *image;
    uint8_t image_look[3];                  // brightness, paper and ink the image was dimmed for
    char title[128];
    bool unsaved, has_return;
    int64_t changed, stats_changed, counted;
    unsigned menu_cursor, mark_cursor, jump_percent, jump_section, text_size;
    place_t return_to;                      // where the last jump started
} reader;

bool reader_active(void) { return reader.state != NULL; }

// ---- Place in the book -------------------------------------------------------

static uint64_t total_size(void) {
    uint64_t total = 0;
    for (unsigned i = 0; i < reader.state->sections && i < MAX_SECTIONS; i++) total += reader.state->sizes[i];
    return total ? total : 1;
}

static uint32_t position(void) {            // in millionths of the book
    uint64_t before = book_page()->byte;
    for (unsigned i = 0; i < book_current_section() && i < MAX_SECTIONS; i++) before += reader.state->sizes[i];
    const uint64_t value = before * 1000000 / total_size();
    return value > 1000000 ? 1000000 : value;
}

static unsigned permille(void) { return position() / 1000; }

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
    for (unsigned i = 0; i < reader.state->mark_count; i++) {
        const mark_t *mark = &reader.state->marks[i];
        if (mark->section == book_current_section() && mark->offset >= page->offset &&
            mark->offset < book_page_end()) return i;
    }
    return -1;
}

static void state_changed(void) {
    reader.unsaved = ui.dirty = true;
    reader.changed = hal_ms();
}

static void drop_image(void) {
    free(reader.image);
    reader.image = NULL;
}

static void moved(void) {
    drop_image();
    reader.state->last = mark_here();
    if (reader.stat) {
        reader.stat->permille = reader.state->last.permille;
        if (reader.stat->permille >= DONE_PERMILLE) reader.stat->done = true;
        ui_stats_changed();
    }
    state_changed();
}

static void save_state(void) {
    if (reader.unsaved && !store_save_book(reader.state)) ui_toast("Could not save to SD card");
    reader.unsaved = false;
}

// ---- Time --------------------------------------------------------------------

// Adds the time since the last key. A long gap means the reader was put down.
static void count_time(void) {
    const int64_t now = hal_ms(), passed = now - reader.counted;
    if (reader.stat && passed >= 1000) {
        reader.stat->seconds += (passed < AWAY_MS ? passed : AWAY_MS) / 1000;
        ui_stats_changed();
        reader.counted = now;
    }
}

// ---- Bookmarks ---------------------------------------------------------------

static void remove_mark(unsigned index) {
    reader.state->mark_count--;
    memmove(&reader.state->marks[index], &reader.state->marks[index + 1],
            (reader.state->mark_count - index) * sizeof(mark_t));
    state_changed();
}

static void toggle_mark(void) {
    const int existing = mark_on_page();
    if (existing >= 0) {
        remove_mark(existing);
        ui_toast("Bookmark removed");
        return;
    }
    if (reader.state->mark_count == MAX_MARKS) {
        ui_toast("All 50 bookmarks are used");
        return;
    }
    const mark_t mark = mark_here();
    mark_t *marks = reader.state->marks;
    unsigned at = reader.state->mark_count++;
    for (; at && (marks[at - 1].section > mark.section ||
                  (marks[at - 1].section == mark.section && marks[at - 1].offset > mark.offset)); at--)
        marks[at] = marks[at - 1];
    marks[at] = mark;
    state_changed();
    ui_toast("Bookmark added");
}

// ---- Opening and closing -----------------------------------------------------

static void release(void) {
    book_close();
    drop_image();
    free(reader.state);
    reader.state = NULL;
    reader.stat = NULL;
}

static void close_book(void) {
    count_time();
    save_state();
    ui_save();
    ui_back_to(&reading_screen);        // from the menu
    release();
    ui_back();
}

static void card_failed(void) {
    release();
    ui_card_failed();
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
    ui_busy(text);
}

static bool load_state(const char *path, uint32_t size) {
    reader.state = calloc(1, sizeof(*reader.state));
    if (!reader.state) return false;
    store_select(path_name(path), size);
    if (store_load_book(reader.state) && reader.state->sections == book_sections()) return true;
    memset(reader.state, 0, sizeof(*reader.state));
    reader.state->sections = book_sections();
    book_measure(reader.state->sizes, measuring);
    return true;
}

void reader_open(const char *path) {
    char kept[PATH_CAP_MAX];                    // `path` may belong to the screen being left
    snprintf(kept, sizeof(kept), "%s", path);
    if (!path_exists(kept)) {
        ui_toast("Book not found. Open it from Books");
        return;
    }
    ui_busy("Opening...");
    if (ui_screen()->hide) ui_screen()->hide();         // its memory is better spent on the book
    const uint32_t size = path_size(kept);
    reader.text_size = ui.settings.text_size;
    book_set_text_size(text_sizes[reader.text_size]);
    epub_result_t result = book_open(kept);
    if (result == EPUB_OK && cover_state(path_name(kept), size) == COVER_MISSING) cover_make(path_name(kept), size);
    if (result == EPUB_OK && !load_state(kept, size)) result = EPUB_MEMORY;
    if (result == EPUB_OK && !book_goto((place_t){reader.state->last.section, reader.state->last.offset}))
        result = book_error() == EPUB_OK ? EPUB_BAD : book_error();
    if (result != EPUB_OK) {
        release();
        if (ui_screen()->show) ui_screen()->show();
        ui_toast(problem(result));
        return;
    }
    book_title(reader.title, kept);             // volumes of a series often share one EPUB title
    snprintf(ui.settings.last, sizeof(ui.settings.last), "%s", relative_path(kept));
    ui_settings_changed();
    reader.stat = stats_record(relative_path(kept), size);
    if (reader.stat) stats_opened(reader.stat);
    reader.has_return = false;
    reader.counted = reader.stats_changed = hal_ms();
    ui_open(&reading_screen);
    moved();
}

// ---- Reading -----------------------------------------------------------------

static void after_move(bool ok) {
    if (ok) moved();
    else if (book_error() == EPUB_IO) card_failed();
    else if (book_error() == EPUB_OK) {
        if (reader.stat) reader.stat->done = true;
        ui_stats_changed();
        ui_toast("End of the book");
    } else ui_toast(problem(book_error()));
}

static void next_page(void) {
    const uint32_t before = position();
    const bool ok = book_next();
    if (ok && reader.stat) {
        const uint32_t now = position();
        reader.stat->pages++;
        if (now > before) reader.stat->gained += now - before;
    }
    after_move(ok);
}

static void previous_page(void) {
    if (book_previous()) moved();
    else if (book_error() == EPUB_IO) card_failed();
}

static void start_jump(void) {
    reader.return_to = (place_t){book_current_section(), book_page()->offset};
    reader.has_return = true;
    ui_back_to(&reading_screen);
    ui_busy("Opening...");
}

static void jump(place_t to) {
    start_jump();
    after_move(book_goto(to));
}

static void jump_to_percent(unsigned percent) {
    uint64_t target = total_size() * percent / 100;
    unsigned section = 0;
    while (section + 1u < reader.state->sections && section + 1 < MAX_SECTIONS && target >= reader.state->sizes[section])
        target -= reader.state->sizes[section++];
    start_jump();
    after_move(book_goto_byte(section, target));
}

static void open_menu(void) {
    reader.menu_cursor = 0;
    reader.jump_percent = permille() / 10;
    reader.jump_section = book_current_section();
    ui_open(&menu_screen);
}

static void reading_show(void) {
    if (!reader.state || reader.text_size == ui.settings.text_size) return;
    const place_t here = {book_current_section(), book_page()->offset};
    reader.text_size = ui.settings.text_size;
    book_set_text_size(text_sizes[reader.text_size]);
    ui_busy("Resizing...");
    after_move(book_goto(here));
}

static void reading_draw(const colors_t *c) {
    if (!reader.state) return;                          // while closing
    const page_t *page = book_page();
    const unsigned height = book_line_height(), size = text_sizes[reader.text_size];
    for (unsigned i = 0; i < page->lines; i++)
        if (page->line[i].text[0])
            gfx_text(page->line[i].x, PAGE_TOP + i * height, page->line[i].text, c->ink, size);
    if (page->image) {
        const int x = (LCD_W - page->image_w) / 2;
        const int y = PAGE_TOP + page->image_line * height + (page->image_lines * height - page->image_h) / 2;
        if (reader.image) gfx_image(x, y, page->image_w, page->image_h, reader.image);
        else gfx_text(LCD_W / 2 - 27, y + page->image_h / 2 - 6, "(picture)", c->muted, 100);
    }

    char right[32], battery[16] = "";
    if (ui.battery >= 0) snprintf(battery, sizeof(battery), "%d%%", ui.battery);
    const unsigned done = permille();
    snprintf(right, sizeof(right), "%u.%u%%  %s", done / 10, done % 10, battery);
    gfx_fill(PAGE_MARGIN, 119, PAGE_WIDTH, 1, c->select);
    gfx_fill(PAGE_MARGIN, 119, PAGE_WIDTH * done / 1000, 1, c->muted);
    const bool marked = mark_on_page() >= 0;
    if (marked) gfx_text(PAGE_MARGIN - 2, HINT_Y, "\xe2\x98\x85", c->ink, 100);
    draw_fitted(PAGE_MARGIN + (marked ? 12 : 0), HINT_Y, reader.title,
                PAGE_WIDTH - 28 - gfx_width(right, strlen(right), 100), c->muted);
    draw_right(LCD_W - PAGE_MARGIN, HINT_Y, right, c->muted);
}

// Pictures arrive after their page, dimmed on dark paper so they do not glare.
static void load_image(void) {
    const settings_t *s = &ui.settings;
    const pair_t pair = ui_pair(true);
    const uint8_t look[] = {s->brightness, pair.paper, pair.ink};
    if (memcmp(look, reader.image_look, sizeof(look))) drop_image();
    if (reader.image || !book_page()->image) return;
    memcpy(reader.image_look, look, sizeof(look));
    hal_trace("picture");
    reader.image = book_image();
    hal_trace("reading");
    if (!reader.image) return;
    const unsigned percent = (theme_dark(pair.paper) ? 60 : 100) * ui_pixel_percent() / 100;
    const unsigned pixels = book_page()->image_w * book_page()->image_h;
    for (unsigned i = 0; percent < 100 && i < pixels; i++) reader.image[i] = gfx_dim(reader.image[i], percent);
    ui.dirty = true;
}

// Called about a hundred times a second while a book is open.
void reader_tick(bool drawn) {
    if (!reader.state) return;
    if (drawn && ui_screen() == &reading_screen) load_image();
    const int64_t now = hal_ms();
    if (reader.unsaved && now - reader.changed > SAVE_DELAY_MS) save_state();
    if (now - reader.stats_changed > STATS_DELAY_MS) {
        reader.stats_changed = now;
        ui_save();
    }
}

void reader_sleep(void) {
    if (!reader.state) return;
    count_time();
    save_state();
}

void reader_wake(void) { reader.counted = hal_ms(); }

static void reading_key(hal_key_t key) {
    count_time();
    switch (key.code) {
        case KEY_RIGHT: case KEY_DOWN: case KEY_ENTER: next_page(); break;
        case KEY_LEFT: case KEY_UP: previous_page(); break;
        case KEY_TAB: open_menu(); break;
        case KEY_BACK: close_book(); break;
        case KEY_DELETE:
            if (reader.has_return) jump(reader.return_to);
            break;
        default:
            if (key.ch == ' ') next_page();
            else if (key.ch == 'b') toggle_mark();
            else if (key.ch == 'm') open_menu();
    }
}

// ---- Menu --------------------------------------------------------------------

static const char *item_text(item_t item, char value[24]) {
    value[0] = 0;
    switch (item) {
        case ITEM_MARKS: snprintf(value, 24, "%u", reader.state->mark_count); return "Bookmarks";
        case ITEM_TOGGLE_MARK: return mark_on_page() >= 0 ? "Remove this bookmark" : "Bookmark this page";
        case ITEM_PERCENT: snprintf(value, 24, "< %u%% >", reader.jump_percent); return "Jump to";
        case ITEM_SECTION: snprintf(value, 24, "< %u of %u >", reader.jump_section + 1, book_sections()); return "Section";
        case ITEM_BRIGHTNESS: snprintf(value, 24, "< %u >", ui.settings.brightness); return "Brightness";
        case ITEM_TEXT: snprintf(value, 24, "< %u%% >", text_sizes[ui.settings.text_size]); return "Text size";
        default: return "Close book";
    }
}

static void menu_draw(const colors_t *c) {
    if (!reader.state) return;
    char right[16];
    percent_text(right, permille());
    draw_header(reader.title, right, c);
    for (unsigned i = 0; i < ITEM_COUNT; i++) {
        char value[24];
        const char *label = item_text(i, value);
        draw_row(i, i == reader.menu_cursor, ICON_NONE, label, value, c);
    }
    const bool jumps = reader.menu_cursor == ITEM_PERCENT || reader.menu_cursor == ITEM_SECTION;
    draw_hint(jumps ? "Left/Right choose  Enter go" : reader.menu_cursor == ITEM_BRIGHTNESS ||
              reader.menu_cursor == ITEM_TEXT ?
              "Left/Right change  Esc back" : "Enter open  Esc back to page", c);
}

static void menu_key(hal_key_t key) {
    const int step = key_step(key);
    if (key.code == KEY_UP || key.code == KEY_DOWN) {
        reader.menu_cursor = moved_cursor(reader.menu_cursor, ITEM_COUNT, key.code, 1);
        return;
    }
    if (key.code == KEY_BACK || key.code == KEY_TAB) return ui_back();
    if (!step && key.code != KEY_ENTER) return;
    ui.dirty = true;
    switch ((item_t)reader.menu_cursor) {
        case ITEM_PERCENT:
            if (!step) jump_to_percent(reader.jump_percent);
            else if ((int)reader.jump_percent + step >= 0 && reader.jump_percent + step <= 100) reader.jump_percent += step;
            return;
        case ITEM_SECTION:
            if (!step) jump((place_t){reader.jump_section, 0});
            else if ((int)reader.jump_section + step >= 0 && reader.jump_section + step < book_sections())
                reader.jump_section += step;
            return;
        case ITEM_BRIGHTNESS: ui_change_brightness(step); return;
        case ITEM_TEXT:             // the page is laid out again on going back to it
            if (ui.settings.text_size + step < 0 || ui.settings.text_size + step >= (int)COUNT(text_sizes)) return;
            ui.settings.text_size += step;
            return ui_settings_changed();
        default: break;
    }
    if (step) return;
    switch ((item_t)reader.menu_cursor) {
        case ITEM_MARKS:
            reader.mark_cursor = 0;
            ui_open(&marks_screen);
            break;
        case ITEM_TOGGLE_MARK: toggle_mark(); break;
        default: close_book();
    }
}

// ---- Bookmarks ---------------------------------------------------------------

static void marks_draw(const colors_t *c) {
    if (!reader.state) return;
    const unsigned count = reader.state->mark_count;
    char right[16];
    snprintf(right, sizeof(right), "%u", count);
    draw_header("Bookmarks", right, c);
    if (!count) {
        gfx_text(LIST_LEFT, 40, "None yet.", c->ink, 100);
        gfx_text(LIST_LEFT, 56, "Press B while reading to add one.", c->ink, 100);
    }
    const unsigned first = first_row(reader.mark_cursor, count, ROWS);
    for (unsigned i = first; i < count && i < first + ROWS; i++) {
        percent_text(right, reader.state->marks[i].permille);
        draw_row(i - first, i == reader.mark_cursor, ICON_NONE, reader.state->marks[i].text, right, c);
    }
    draw_hint("Enter go  Del remove  Esc back", c);
}

static void marks_key(hal_key_t key) {
    const unsigned count = reader.state->mark_count;
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_TAB) return ui_back_to(&reading_screen);
    if (!count) return;
    if (key.code == KEY_ENTER) {
        const mark_t *mark = &reader.state->marks[reader.mark_cursor];
        jump((place_t){mark->section, mark->offset});
    } else if (key.code == KEY_DELETE) {
        remove_mark(reader.mark_cursor);
        if (reader.mark_cursor && reader.mark_cursor == reader.state->mark_count) reader.mark_cursor--;
    } else reader.mark_cursor = moved_cursor(reader.mark_cursor, count, key.code, ROWS);
}

const screen_t reading_screen = {.show = reading_show, .draw = reading_draw, .key = reading_key};
const screen_t menu_screen = {.draw = menu_draw, .key = menu_key};
const screen_t marks_screen = {.draw = marks_draw, .key = marks_key};
