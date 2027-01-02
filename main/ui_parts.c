// Drawing helpers, the small menu over a screen, and the screen for typing a name.
#include "screens.h"
#include "utf8.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// ---- Text --------------------------------------------------------------------

void draw_right(int right, int y, const char *text, uint16_t color) {
    gfx_text(right - gfx_width(text, strlen(text), 100), y, text, color, 100);
}

void draw_middle(int center, int y, const char *text, uint16_t color) {
    gfx_text(center - gfx_width(text, strlen(text), 100) / 2, y, text, color, 100);
}

// Long names keep their ending when it carries a volume number.
void draw_fitted(int x, int y, const char *text, int width, uint16_t color) {
    char shortened[160];
    const size_t n = strlen(text);
    const size_t tail = width > 90 && n > 10 && strpbrk(text + n - 10, "0123456789") ? 10 : 0;
    gfx_ellipsis(shortened, sizeof(shortened), text, width, tail);
    gfx_text(x, y, shortened, color, 100);
}

void draw_rolling(int x, int y, const char *text, int width, uint16_t color) {
    const int hidden = gfx_width(text, strlen(text), 100) - width, rolled = hidden > 0 ? ui_roll(y, hidden) : -1;
    if (rolled < 0) return draw_fitted(x, y, text, width, color);
    gfx_clip(x, x + width);
    gfx_text(x - rolled, y, text, color, 100);
    gfx_clip(0, LCD_W);
}

void percent_text(char out[8], unsigned permille) { snprintf(out, 8, "%u%%", (permille + 5) / 10); }

void time_text(char out[16], uint32_t seconds) {
    const unsigned minutes = seconds / 60;
    if (minutes < 60) snprintf(out, 16, "%um", minutes);
    else snprintf(out, 16, "%uh %02um", minutes / 60 % 100000, minutes % 60);
}

void book_title(char out[128], const char *path) {
    const char *name = path_name(path);
    size_t n = strlen(name);
    if (n > 5 && !strcasecmp(name + n - 5, ".epub")) n -= 5;
    if (n > 127) for (n = 127; n && utf8_is_cont(name[n]); n--) {}
    memcpy(out, name, n);
    out[n] = 0;
}

// ---- Parts of a screen -------------------------------------------------------

void draw_header(const char *title, const char *right, const colors_t *c) {
    char battery[16] = "";
    if (!right && ui.battery >= 0) snprintf(battery, sizeof(battery), "%d%%", ui.battery);
    if (!right) right = battery;
    draw_fitted(PAGE_MARGIN, 1, title, LCD_W - 24 - gfx_width(right, strlen(right), 100), c->muted);
    draw_right(LIST_RIGHT, 1, right, c->muted);
    gfx_fill(PAGE_MARGIN, 14, LCD_W - 2 * PAGE_MARGIN, 1, c->select);
}

void draw_hint(const char *text, const colors_t *c) { gfx_text(LIST_LEFT, HINT_Y, text, c->muted, 100); }

void draw_row(unsigned row, bool selected, icon_t icon, const char *left, const char *right, const colors_t *c) {
    const int y = LIST_TOP + row * ROW_H;
    if (selected) gfx_fill(3, y - 1, LCD_W - 6, ROW_H - 1, c->select);
    gfx_icon(LIST_LEFT, y, icon, 1, c->ink);
    const int x = LIST_LEFT + (icon == ICON_NONE ? 0 : ICON_GAP);
    (selected ? draw_rolling : draw_fitted)(x, y, left, LIST_RIGHT - 8 - gfx_width(right, strlen(right), 100) - x, c->ink);
    draw_right(LIST_RIGHT, y, right, c->muted);
}

void draw_button(int x, int y, int w, int h, icon_t icon, int scale, const char *label, const char *value,
                 bool selected, const colors_t *c) {
    if (y >= ui.strip_y + STRIP_H || y + h <= ui.strip_y) return;
    const int spare = h - 2 - 12 * scale - 12 - (value ? 12 : 0), gap = spare / 3, top = y + 1 + gap + spare % 3;
    const int text = top + 12 * scale + gap;
    if (selected) gfx_fill(x, y, w, h, c->select);
    gfx_box(x, y, w, h, selected ? c->ink : c->select);
    gfx_icon(x + (w - 12 * scale) / 2, top, icon, scale, c->ink);
    draw_middle(x + w / 2, text, label, selected || value ? c->ink : c->muted);
    if (value) draw_middle(x + w / 2, text + 12, value, selected ? c->ink : c->muted);
}

corner_t draw_window(const char *title, int w, int h, const colors_t *c) {
    const corner_t at = {(LCD_W - w) / 2, (LCD_H - h) / 2 - 2};
    gfx_box(at.x - 1, at.y - 1, w + 2, h + 2, c->muted);
    gfx_fill(at.x, at.y, w, h, c->paper);
    draw_middle(LCD_W / 2, at.y + 4, title, c->muted);
    return at;
}

void draw_bar(int x, int y, int w, int h, unsigned permille, uint16_t back, const colors_t *c) {
    gfx_fill(x, y, w, h, back);
    if (permille) gfx_fill(x, y, 1 + (w - 1) * (permille > 1000 ? 1000 : permille) / 1000, h, c->ink);
}

// "Oz 02" -> "02", "The Time Machine" -> "TT", "Dracula" -> "Dr".
static void label_of(char out[8], const char *name) {
    size_t digits = 0, at = 0;
    for (size_t i = 1; name[i]; i++) {
        size_t n = 0;
        while (isdigit((unsigned char)name[i + n])) n++;
        if (n && n <= 3 && !isalnum((unsigned char)name[i - 1])) at = i, digits = n;
        if (n) i += n - 1;
    }
    if (digits) {
        snprintf(out, 8, "%.*s", (int)digits, name + at);
        return;
    }
    size_t first = 0, second = 0;
    utf8_decode(name, strlen(name), 0, &first);
    const char *space = strchr(name, ' '), *next = space && space[1] ? space + 1 : name + first;
    if (*next) utf8_decode(next, strlen(next), 0, &second);
    snprintf(out, 8, "%.*s%.*s", (int)first, name, (int)second, next);
}

void draw_cover(int x, int y, int w, int h, const uint16_t *pixels, const char *name, const colors_t *c) {
    if (y >= ui.strip_y + STRIP_H || y + h <= ui.strip_y) return;
    if (pixels) {
        const unsigned percent = ui_pixel_percent() * (theme_dark(ui_pair(false).paper) ? 75 : 100) / 100;
        uint16_t line[LCD_W];
        for (int row = 0; row < h; row++) {
            if (y + row < ui.strip_y || y + row >= ui.strip_y + STRIP_H) continue;
            for (int col = 0; col < w; col++) line[col] = gfx_dim(pixels[row * w + col], percent);
            gfx_image(x, y + row, w, 1, line);
        }
        return;
    }
    static const uint8_t back[][3] = {{70, 30, 30}, {26, 50, 74}, {40, 64, 40}, {66, 44, 80}, {90, 66, 24}, {30, 66, 70}};
    static const uint8_t front[][3] = {{220, 170, 120}, {180, 200, 210}, {200, 200, 140}, {210, 170, 210}, {240, 210, 140}, {160, 220, 210}};
    unsigned hash = 5381;
    for (const char *p = name; *p; p++) hash = hash * 33 + (uint8_t)*p;
    const uint8_t *b = back[hash % COUNT(back)], *f = front[hash % COUNT(back)];
    const unsigned percent = ui_pixel_percent();
    const uint16_t ink = gfx_dim(gfx_rgb(f[0], f[1], f[2]), percent);
    char label[8];
    label_of(label, name);
    gfx_fill(x, y, w, h, gfx_dim(gfx_rgb(b[0], b[1], b[2]), percent));
    gfx_box(x + 2, y + 2, w - 4, h - 4, ink);
    draw_middle(x + w / 2, y + h / 2 - 6, label, ink);
    (void)c;
}

void draw_pixels(int x, int y, int w, int h, const uint16_t *pixels) {
    for (int row = 0; row < h; row++) {
        if (y + row < ui.strip_y || y + row >= ui.strip_y + STRIP_H) continue;
        uint16_t line[LCD_W];
        for (int col = 0; col < w; col++) line[col] = gfx_dim(pixels[row * w + col], ui_pixel_percent());
        gfx_image(x, y + row, w, 1, line);
    }
}

// ---- Moving through a list ---------------------------------------------------

unsigned first_row(unsigned cursor, unsigned count, unsigned rows) {
    if (count <= rows || cursor < rows / 2) return 0;
    return cursor - rows / 2 > count - rows ? count - rows : cursor - rows / 2;
}

unsigned moved_cursor(unsigned cursor, unsigned count, key_code_t key, unsigned page) {
    int next = cursor;
    if (key == KEY_UP) next--;
    if (key == KEY_DOWN) next++;
    if (key == KEY_LEFT) next -= page;
    if (key == KEY_RIGHT) next += page;
    if (next >= (int)count) next = (int)count - 1;
    ui.dirty = true;
    return next < 0 ? 0 : next;
}

// Across is one item, down is one row.
unsigned moved_in_grid(unsigned cursor, unsigned count, unsigned columns, key_code_t key) {
    const int step = key == KEY_LEFT ? -1 : key == KEY_RIGHT ? 1 : key == KEY_UP ? -(int)columns : key == KEY_DOWN ? (int)columns : 0;
    const int next = (int)cursor + step;
    ui.dirty = true;
    if (next >= 0 && next < (int)count) return next;
    // Down into a last row that is shorter.
    return key == KEY_DOWN && cursor / columns < (count - 1) / columns ? count - 1 : cursor;
}

int key_step(hal_key_t key) { return key.code == KEY_LEFT ? -1 : key.code == KEY_RIGHT ? 1 : 0; }

// ---- Small menu --------------------------------------------------------------

static struct {
    char title[128], note[2][48];
    const char *items[6];
    unsigned count, cursor;
    int now;                    // the item in use, or -1
    choose_fn choose;
} popup;

void popup_open(const char *title, const char *note, const char *note2, const char *const *items, unsigned count,
                choose_fn choose) {
    snprintf(popup.title, sizeof(popup.title), "%s", title);
    snprintf(popup.note[0], sizeof(popup.note[0]), "%s", note ? note : "");
    snprintf(popup.note[1], sizeof(popup.note[1]), "%s", note2 ? note2 : "");
    popup.count = count < COUNT(popup.items) ? count : COUNT(popup.items);
    for (unsigned i = 0; i < popup.count; i++) popup.items[i] = items[i];
    popup.cursor = 0;
    popup.now = -1;
    popup.choose = choose;
    ui.dirty = true;
}

void popup_now(unsigned item) { popup.now = popup.cursor = item; }

bool popup_active(void) { return popup.choose != NULL; }

void popup_close(void) {
    popup.choose = NULL;
    ui.dirty = true;
}

void popup_draw(const colors_t *c) {
    const unsigned notes = (popup.note[0][0] != 0) + (popup.note[1][0] != 0);
    static const char *const keys = "Enter use  Esc cancel";
    const bool choice = popup.now >= 0;
    int width = choice ? gfx_width(keys, strlen(keys), 100) : 110;
    for (unsigned i = 0; i < popup.count + notes; i++) {
        const char *text = i < popup.count ? popup.items[i] : popup.note[i - popup.count];
        const int w = gfx_width(text, strlen(text), 100);
        if (w > width) width = w;
    }
    const int title = gfx_width(popup.title, strlen(popup.title), 100);
    if (title > width) width = title < 180 ? title : 180;
    const int w = width + 16, h = 22 + (popup.count + notes + choice) * 14, x = (LCD_W - w) / 2, y = (LCD_H - h) / 2 - 2;
    gfx_box(x - 1, y - 1, w + 2, h + 2, c->muted);
    gfx_fill(x, y, w, h, c->paper);
    draw_rolling(x + 8, y + 3, popup.title, width, c->muted);
    int line = y + 18;
    for (unsigned i = 0; i < notes; i++, line += 14) gfx_text(x + 8, line, popup.note[i], c->muted, 100);
    for (unsigned i = 0; i < popup.count; i++, line += 14) {
        if (i == popup.cursor) gfx_fill(x + 2, line - 1, w - 4, 14, c->select);
        gfx_text(x + 8, line, popup.items[i], c->ink, 100);
        if ((int)i == popup.now) draw_right(x + w - 8, line, "now", c->muted);
    }
    if (choice) gfx_text(x + 8, line, keys, c->muted, 100);
}

void popup_key(hal_key_t key) {
    if (key.code == KEY_UP || key.code == KEY_DOWN) popup.cursor = moved_cursor(popup.cursor, popup.count, key.code, 1);
    else if (key.code == KEY_BACK || key.code == KEY_TAB) popup_close();
    else if (key.code == KEY_ENTER) {
        const choose_fn choose = popup.choose;
        popup_close();
        choose(popup.cursor);
    }
}

// ---- Typing a name -----------------------------------------------------------

static struct {
    char title[64], note[48], text[64];
    unsigned size;                      // of `text` in use
    bool password;
    void (*done)(const char *name);
} name;

void ask_name(const char *title, const char *initial, const char *note, void (*done)(const char *)) {
    snprintf(name.title, sizeof(name.title), "%s", title);
    snprintf(name.note, sizeof(name.note), "%s", note);
    name.size = FOLDER_NAME;
    name.password = false;
    snprintf(name.text, sizeof(name.text), "%s", strlen(initial) < name.size ? initial : "");
    name.done = done;
    ui_open(&name_screen);
}

void ask_password(const char *title, void (*done)(const char *)) {
    ask_name(title, "", "It is kept on the SD card.", done);
    name.size = sizeof(name.text);
    name.password = true;
}

static void name_show(void) { hal_typing(true); }
static void name_hide(void) { hal_typing(false); }

static void name_draw(const colors_t *c) {
    draw_header(name.title, NULL, c);
    gfx_text(LIST_LEFT, 24, name.password ? "Password" : "Folder name", c->ink, 100);
    gfx_box(LIST_LEFT, 40, LCD_W - 2 * LIST_LEFT, 20, c->muted);
    const char *shown = name.text;                      // the end of a long one
    while (gfx_width(shown, strlen(shown), 100) > LCD_W - 2 * LIST_LEFT - 12) shown++;
    const int x = gfx_text(13, 44, shown, c->ink, 100);
    gfx_fill(x + 1, 43, 1, 14, c->ink);
    gfx_text(LIST_LEFT, 68, name.note, c->muted, 100);
    gfx_text(LIST_LEFT, 82, "Aa for capitals.", c->muted, 100);
    draw_hint(name.password ? "Type  Enter join  Esc cancel" : "Type  Enter save  Esc cancel", c);
}

static void name_key(hal_key_t key) {
    size_t n = strlen(name.text);
    ui.dirty = true;
    if (key.code == KEY_BACK) return ui_back();
    if (key.code == KEY_DELETE) {
        while (n && utf8_is_cont(name.text[n - 1])) n--;
        if (n) name.text[n - 1] = 0;
    } else if (key.code == KEY_CHAR) {
        if (!name.password && strchr("\\/:*?\"<>|", key.ch)) return ui_toast("Not allowed in a folder name");
        if ((!n && !name.password && (key.ch == ' ' || key.ch == '.')) || n + 1 >= name.size) return;
        name.text[n] = key.ch;
        name.text[n + 1] = 0;
    } else if (key.code == KEY_ENTER) {
        while (!name.password && n && (name.text[n - 1] == ' ' || name.text[n - 1] == '.')) name.text[--n] = 0;   // FAT drops these
        if (!n) return ui_toast(name.password ? "Type the password first" : "Type a name first");
        if (name.password && n < 8) return ui_toast("It has 8 characters or more");
        char chosen[sizeof(name.text)];
        strcpy(chosen, name.text);
        ui_back();
        name.done(chosen);
    }
}

const screen_t name_screen = {.show = name_show, .hide = name_hide, .draw = name_draw, .key = name_key};
