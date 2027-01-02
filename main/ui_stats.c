// What has been read: totals, series, and one book.
#include "covers.h"
#include "screens.h"
#include <stdlib.h>
#include <string.h>

enum { VISIBLE_BOOKS = 3, VISIBLE_SERIES = 2, MAX_SERIES = 24 };

// ---- Overview ----------------------------------------------------------------

static struct {
    stat_t **books;                 // in progress, last opened first
    unsigned count, cursor, finished;
    uint32_t seconds, pages;
} all;

static void stats_hide(void) {
    free(all.books);
    all.books = NULL;
    all.count = 0;
}

static void stats_show(void) {
    stats_hide();
    all.seconds = all.pages = all.finished = 0;
    for (unsigned i = 0; i < stats_count(); i++) {
        all.seconds += stats_at(i)->seconds;
        all.pages += stats_at(i)->pages;
        all.finished += stats_at(i)->done;
    }
    all.books = calloc(stats_count() + 1, sizeof(*all.books));
    if (all.books) all.count = stats_reading(all.books);
    if (all.cursor >= all.count) all.cursor = 0;
}

static void draw_total(unsigned index, const char *value, const char *label, const colors_t *c) {
    const int x = 6 + index * 58;
    gfx_box(x, 19, 54, 32, c->select);
    draw_middle(x + 27, 22, value, c->ink);
    draw_middle(x + 27, 35, label, c->muted);
}

static void stats_draw(const colors_t *c) {
    char text[16];
    draw_header("Stats", "Overview", c);
    time_text(text, all.seconds);
    draw_total(0, text, "read", c);
    snprintf(text, sizeof(text), "%u", all.count);
    draw_total(1, text, "reading", c);
    snprintf(text, sizeof(text), "%u", all.finished);
    draw_total(2, text, "finished", c);
    snprintf(text, sizeof(text), "%lu", (unsigned long)all.pages);
    draw_total(3, text, "pages", c);
    gfx_text(LIST_LEFT, 56, all.count ? "In progress" : "No book in progress.", c->muted, 100);
    const unsigned first = first_row(all.cursor, all.count, VISIBLE_BOOKS);
    for (unsigned i = first; i < all.count && i < first + VISIBLE_BOOKS; i++) {
        const int y = 70 + (i - first) * ROW_H;
        const bool selected = i == all.cursor;
        char title[128];
        if (selected) gfx_fill(3, y - 1, LCD_W - 6, ROW_H - 1, c->select);
        book_title(title, all.books[i]->path);
        (selected ? draw_rolling : draw_fitted)(LIST_LEFT, y, title, 112, c->ink);
        draw_bar(126, y + 4, 74, 5, all.books[i]->permille, selected ? c->paper : c->select, c);
        percent_text(text, all.books[i]->permille);
        draw_right(LIST_RIGHT, y, text, c->ink);
    }
    draw_hint(all.count ? "Enter details  Right series" : "Right series  Esc back", c);
}

static void stats_key(hal_key_t key) {
    if (key.code == KEY_BACK) ui_back();
    else if (key.code == KEY_RIGHT) ui_open(&series_screen);
    else if (key.code == KEY_ENTER && all.count) book_stats_open(all.books[all.cursor]);
    else if (key.code == KEY_UP || key.code == KEY_DOWN) all.cursor = moved_cursor(all.cursor, all.count, key.code, 1);
}

// ---- Series ------------------------------------------------------------------

typedef struct {
    char *folder;                   // from the card's root
    const stat_t *latest;           // last opened and not finished
    uint32_t opened;                // of the last opened book, to sort by
    unsigned books, started, done, sum;     // sum: per mille of every book together
} series_t;

static struct { series_t *items; unsigned count, cursor; } series;

static void series_hide(void) {
    for (unsigned i = 0; i < series.count; i++) free(series.items[i].folder);
    free(series.items);
    series.items = NULL;
    series.count = 0;
}

// A series is a folder with more than one book that is neither the main folder nor a category.
static bool is_series(const char *folder) {
    char parent[PATH_CAP_MAX];
    if (!folder[0] || !strcmp(folder, ui.settings.books)) return false;
    snprintf(parent, sizeof(parent), "%s", folder);
    path_parent(parent);
    return strcmp(parent, ui.settings.books) || store_category(&ui.settings, path_name(folder)) < 0;
}

static series_t *series_for(const char *folder) {
    for (unsigned i = 0; i < series.count; i++)
        if (!strcmp(series.items[i].folder, folder)) return &series.items[i];
    if (series.count == MAX_SERIES || !is_series(folder)) return NULL;
    char path[PATH_CAP_MAX];
    card_path(path, folder);
    const unsigned books = library_books(path, 0);
    char *copy = books > 1 ? strdup(folder) : NULL;
    if (!copy) return NULL;
    series.items[series.count] = (series_t){.folder = copy, .books = books};
    return &series.items[series.count++];
}

static int later(const void *a, const void *b) {
    const uint32_t x = ((const series_t *)a)->opened, y = ((const series_t *)b)->opened;
    return x < y ? 1 : x > y ? -1 : 0;
}

static void series_show(void) {
    series_hide();
    series.items = calloc(MAX_SERIES, sizeof(*series.items));
    for (unsigned i = 0; series.items && i < stats_count(); i++) {
        const stat_t *stat = stats_at(i);
        if (!stat->permille && !stat->done) continue;
        char folder[PATH_CAP_MAX];
        snprintf(folder, sizeof(folder), "%s", stat->path);
        path_parent(folder);
        series_t *s = series_for(folder);
        if (!s) continue;
        s->started++;
        s->done += stat->done;
        s->sum += stat->done ? 1000 : stat->permille;
        if (stat->opened > s->opened) s->opened = stat->opened;
        if (!stat->done && (!s->latest || stat->opened > s->latest->opened)) s->latest = stat;
    }
    if (series.count) qsort(series.items, series.count, sizeof(*series.items), later);
    if (series.cursor >= series.count) series.cursor = 0;
}

static void series_draw(const colors_t *c) {
    draw_header("Stats", "Series", c);
    if (!series.count) {
        gfx_text(LIST_LEFT, 40, "No series started.", c->ink, 100);
        gfx_text(LIST_LEFT, 56, "Keep a series in its own folder", c->muted, 100);
        gfx_text(LIST_LEFT, 70, "to see it here.", c->muted, 100);
    }
    const unsigned first = first_row(series.cursor, series.count, VISIBLE_SERIES);
    for (unsigned i = first; i < series.count && i < first + VISIBLE_SERIES; i++) {
        const series_t *s = &series.items[i];
        const int y = 20 + (i - first) * 47;
        const bool selected = i == series.cursor;
        const unsigned permille = s->sum / s->books;
        char text[48], line[180];
        if (selected) gfx_fill(3, y - 2, LCD_W - 6, 43, c->select);
        snprintf(text, sizeof(text), s->done ? "%u of %u finished" : "%u of %u started", s->done ? s->done : s->started, s->books);
        gfx_icon(LIST_LEFT, y, ICON_SERIES, 1, c->ink);
        draw_fitted(LIST_LEFT + ICON_GAP, y, path_name(s->folder), 200 - gfx_width(text, strlen(text), 100), c->ink);
        draw_right(LIST_RIGHT, y, text, c->muted);
        draw_bar(LIST_LEFT, y + 16, LIST_RIGHT - LIST_LEFT, 5, permille, selected ? c->paper : c->select, c);
        percent_text(text, permille);
        draw_right(LIST_RIGHT, y + 25, text, c->ink);
        if (s->latest) {
            char title[128], percent[8];
            book_title(title, s->latest->path);
            percent_text(percent, s->latest->permille);
            snprintf(line, sizeof(line), "Now: %s, %s", title, percent);
        } else strcpy(line, s->done == s->books ? "All finished" : "Ready for the next one");
        draw_fitted(LIST_LEFT, y + 25, line, 190, c->muted);
    }
    draw_hint(series.count ? "Enter books  Left overview" : "Left overview", c);
}

static void series_key(hal_key_t key) {
    if (key.code == KEY_LEFT) ui_back();
    else if (key.code == KEY_BACK) ui_home();
    else if (key.code == KEY_ENTER && series.count) {
        char path[PATH_CAP_MAX];
        card_path(path, series.items[series.cursor].folder);
        browse_open(path, NULL, false);
    } else if (key.code == KEY_UP || key.code == KEY_DOWN)
        series.cursor = moved_cursor(series.cursor, series.count, key.code, 1);
}

// ---- One book ----------------------------------------------------------------

static struct { stat_t *stat; uint16_t *cover; } one;

void book_stats_open(stat_t *stat) {
    one.stat = stat;
    ui_open(&book_stats_screen);
}

static void book_hide(void) {
    free(one.cover);
    one.cover = NULL;
}

static void book_show(void) {
    book_hide();
    one.cover = cover_load(path_name(one.stat->path), one.stat->size, true);
}

static void draw_fact(unsigned row, const char *label, const char *value, const colors_t *c) {
    const int y = 20 + row * 15;
    gfx_text(74, y, label, c->muted, 100);
    char shortened[64];
    gfx_ellipsis(shortened, sizeof(shortened), value, 96, 0);
    draw_right(LIST_RIGHT, y, shortened, c->ink);
}

static void book_draw(const colors_t *c) {
    const stat_t *s = one.stat;
    char title[128], text[40], folder[PATH_CAP_MAX], above[PATH_CAP_MAX];
    book_title(title, s->path);
    percent_text(text, s->permille);
    draw_header(title, text, c);
    draw_cover(12, 23, COVER_W, COVER_H, one.cover, title, c);

    snprintf(folder, sizeof(folder), "%s", s->path);
    path_parent(folder);
    snprintf(above, sizeof(above), "%s", folder);
    path_parent(above);
    const bool grouped = is_series(folder);
    const char *category = !strcmp(folder, ui.settings.books) ? "Not sorted" : path_name(grouped ? above : folder);
    if (grouped && store_category(&ui.settings, category) < 0) category = "Not sorted";
    draw_fact(0, "Series", grouped ? path_name(folder) : "none", c);
    draw_fact(1, "Category", category, c);
    draw_fact(2, "Status", s->done ? "Finished" : s->permille ? "Reading" : "Just opened", c);
    time_text(text, s->seconds);
    draw_fact(3, "Time read", text, c);
    snprintf(text, sizeof(text), "%lu", (unsigned long)s->pages);
    draw_fact(4, "Pages", text, c);
    const unsigned left = stats_minutes_left(s);
    char time[16];
    time_text(time, left * 60);
    snprintf(text, sizeof(text), left ? "about %s" : s->done ? "none" : "too early", time);
    draw_fact(5, "Time left", text, c);
    draw_bar(LIST_LEFT, 113, LIST_RIGHT - LIST_LEFT, 4, s->permille, c->select, c);
    draw_hint("Enter read  Esc back", c);
}

static void book_key(hal_key_t key) {
    if (key.code == KEY_BACK) ui_back();
    else if (key.code == KEY_ENTER) {
        char path[PATH_CAP_MAX];
        card_path(path, one.stat->path);
        reader_open(path);
    }
}

const screen_t stats_screen = {.show = stats_show, .hide = stats_hide, .draw = stats_draw, .key = stats_key};
const screen_t series_screen = {.show = series_show, .hide = series_hide, .draw = series_draw, .key = series_key};
const screen_t book_stats_screen = {.show = book_show, .hide = book_hide, .draw = book_draw, .key = book_key};
