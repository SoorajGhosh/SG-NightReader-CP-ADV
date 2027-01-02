#pragma once
// What the screens share. ui.c runs them; each ui_*.c file holds a few.
#include "gfx.h"
#include "hal.h"
#include "library.h"
#include "stats.h"
#include "store.h"
#include "theme.h"

enum {
    ROWS = 7, ROW_H = 15, LIST_TOP = 17, HINT_Y = 122, LIST_LEFT = PAGE_MARGIN + 2, LIST_RIGHT = LCD_W - 8,
    ICON_GAP = 16
};
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

// All but draw and key may be NULL.
typedef struct {
    void (*show)(void);             // load what the screen needs: on opening it and on coming back
    void (*hide)(void);             // give the memory back
    void (*prepare)(void);          // just before drawing, for slow look-ups
    void (*draw)(const colors_t *c);
    void (*key)(hal_key_t key);
    void (*idle)(void);             // no key for a second
    void (*tick)(void);             // every turn of the main loop, also with the screen off
    bool own_sound;                 // `key` plays the key sound itself
} screen_t;

extern const screen_t home_screen, recent_screen;                       // ui_home.c
extern const screen_t stats_screen, series_screen, book_stats_screen;   // ui_stats.c
extern const screen_t welcome_screen, books_screen, categories_screen, tips_screen;     // ui_books.c
extern const screen_t browse_screen, edit_screen, move_screen, picker_screen;           // ui_browse.c
extern const screen_t order_screen;                                     // ui_order.c
extern const screen_t settings_screen;                                  // ui_settings.c
extern const screen_t theme_screen;                                     // ui_theme.c; its pictures: ui_pictures.c
extern const screen_t sound_screen;                                     // ui_sound.c
extern const screen_t files_screen;                                     // ui_files.c
extern const screen_t reading_screen, menu_screen, marks_screen;        // ui_reader.c
extern const screen_t share_screen;                                     // ui_share.c
extern const screen_t name_screen;                                      // ui_parts.c

typedef struct {
    settings_t settings;
    bool dirty, sd_ok;
    int battery;
    int strip_y;                    // the strip being drawn
} ui_t;
extern ui_t ui;

// ---- ui.c: moving between screens and saving ----
void ui_open(const screen_t *screen);
void ui_back(void);
void ui_back_to(const screen_t *screen);
void ui_home(void);
const screen_t *ui_screen(void);
void ui_card_failed(void);
void ui_toast(const char *text);
int ui_roll(int y, int hidden);                 // how far the text at `y` has rolled, of `hidden` pixels; -1 = not now
void ui_busy(const char *text);                 // drawn at once, for work that blocks
void ui_settings_changed(void);
void ui_stats_changed(void);
void ui_save(void);
unsigned ui_pixel_percent(void);
pair_t ui_pair(bool page);                      // the paper and ink in use, for the page or the menus
colors_t ui_colors(bool page);
void ui_theme_changed(void);                    // after a change of theme, picture or where it shows
void ui_change_brightness(int step);
void ui_sound_changed(void);                    // after a change of sound, volume or where it plays
void ui_click(void);                            // the key sound, if this is a place for it

// ---- ui_parts.c: things to draw ----
void draw_right(int right, int y, const char *text, uint16_t color);
void draw_middle(int center, int y, const char *text, uint16_t color);
void draw_fitted(int x, int y, const char *text, int width, uint16_t color);
// The same, but a text that is too long rolls to its end and back. One on a screen, or the last one rolls.
void draw_rolling(int x, int y, const char *text, int width, uint16_t color);
void draw_header(const char *title, const char *right, const colors_t *c);      // right NULL = battery
void draw_hint(const char *text, const colors_t *c);
void draw_row(unsigned row, bool selected, icon_t icon, const char *left, const char *right, const colors_t *c);
// A box with an icon, its name and, unless NULL, a value below.
void draw_button(int x, int y, int w, int h, icon_t icon, int scale, const char *label, const char *value,
                 bool selected, const colors_t *c);
// An empty box in the middle of the screen; returns its top left corner.
typedef struct { int x, y; } corner_t;
corner_t draw_window(const char *title, int w, int h, const colors_t *c);
void draw_bar(int x, int y, int w, int h, unsigned permille, uint16_t back, const colors_t *c);
// A cover, or a coloured tile with a short label when `pixels` is NULL.
void draw_cover(int x, int y, int w, int h, const uint16_t *pixels, const char *name, const colors_t *c);
void draw_pixels(int x, int y, int w, int h, const uint16_t *pixels);
unsigned first_row(unsigned cursor, unsigned count, unsigned rows);
unsigned moved_cursor(unsigned cursor, unsigned count, key_code_t key, unsigned page);
unsigned moved_in_grid(unsigned cursor, unsigned count, unsigned columns, key_code_t key);
int key_step(hal_key_t key);                    // -1 Left, 1 Right, 0 anything else
void percent_text(char out[8], unsigned permille);
void time_text(char out[16], uint32_t seconds);
void book_title(char out[128], const char *path);       // the file name without ".epub"

// A small menu over the screen. `title` and the notes are copied; the items are not.
typedef void (*choose_fn)(unsigned item);
void popup_open(const char *title, const char *note, const char *note2, const char *const *items, unsigned count,
                choose_fn choose);
void popup_now(unsigned item);                  // for a choice: marks and selects the one in use
bool popup_active(void);
void popup_close(void);
void popup_draw(const colors_t *c);
void popup_key(hal_key_t key);

// Asks for a folder name. `done` runs after this screen has closed.
void ask_name(const char *title, const char *initial, const char *note, void (*done)(const char *name));
void ask_password(const char *title, void (*done)(const char *password));       // 8 to 63 characters

// ---- Between the screens ----
// Picking a file on the card to add to the user's own. `added` gets its name, before the screen closes.
enum { ADDED_NAME = PICTURE_NAME };
typedef struct {
    const char *title, *note[2], *refused;
    list_t list;
    icon_t icon;
    bool (*add)(const char *path, const char *name);
    void (*added)(const char *name);
} file_kind_t;
void files_open(const file_kind_t *kind);
void gallery_open(unsigned theme);                              // the pictures for a preset or THEME_CUSTOM
void card_path(char out[PATH_CAP_MAX], const char *relative);   // "/Books" -> "<card>/Books"
const char *relative_path(const char *path);
void books_path(char out[PATH_CAP_MAX]);                        // the main books folder
void folder_moved(const char *from, const char *to);            // absolute; updates every record
bool is_category(const char *path);
const char *path_move(const char *from, const char *to);        // also renames; NULL, or what went wrong
const char *folder_delete(const char *path);                    // only an empty one; the same
void share_open(void);                                          // books over Wi-Fi
void browse_open(const char *path, const char *title, bool hide_categories);
void browse_edit(void);                                         // folders only, Enter edits
void edit_open(const char *path);
void move_open(const char *path, bool to_category);
void order_open(const char *path, unsigned cursor);             // the user's own order of a folder
void picker_open(void);
void category_ask(void);                                        // names and adds a category
void books_chosen(const char *path);                            // a new main folder
void book_stats_open(stat_t *stat);
void toggle_pin(const char *path, uint32_t size);
void reader_open(const char *path);                             // absolute
bool reader_active(void);
void reader_tick(bool drawn);                                   // every turn of the main loop
void reader_sleep(void);                                        // the screen goes off, and on again
void reader_wake(void);
