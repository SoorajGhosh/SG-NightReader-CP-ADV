#pragma once
// Settings and per-book places, kept on the SD card in /.nightreader so they
// survive reinstalling the firmware.
#include "book.h"
#include "picture.h"
#include "sound.h"

enum { MAX_MARKS = 50, MARK_TEXT = 40, PATH_CAP_MAX = 320, MAX_CATEGORIES = 16, FOLDER_NAME = 32 };

typedef struct {
    uint32_t offset;
    uint16_t section, permille;
    char text[MARK_TEXT];
} mark_t;

// Saved as it is: changing it loses every place and bookmark.
typedef struct {
    mark_t last;                        // first, so a listing can read just this
    uint16_t sections, mark_count;
    uint32_t sizes[MAX_SECTIONS];
    mark_t marks[MAX_MARKS];
} book_state_t;

enum { PICTURE_APP = 1, PICTURE_PAGE = 2 };         // where the background picture shows; 3 = both, 0 = nowhere
enum { SOUND_APP = 1, SOUND_PAGE = 2, VOLUMES = 10 };       // where keys sound, in the same way

// Kept as text in settings.txt, one name=value per line. Paths start at the card's root.
typedef struct {
    uint8_t brightness, text_size, screen_off;
    uint8_t theme;                      // a preset of theme.h, or THEME_CUSTOM for the next two lines and `picture`
    uint8_t page_paper, page_ink, app_paper, app_ink;       // indexes into theme.h
    char picture[PICTURE_NAME];         // of the custom theme, a name of picture.h; empty = none
    char theme_picture[PRESET_COUNT][PICTURE_NAME];     // chosen instead of a preset's own; empty = its own
    uint8_t picture_on, picture_strength;
    char sound[SOUND_NAME];             // a name of sound.h
    uint8_t sound_on, sound_volume;
    bool grid;
    char books[PATH_CAP_MAX];           // the main books folder, empty until chosen
    char last[PATH_CAP_MAX];            // the book to resume
    char category[MAX_CATEGORIES][FOLDER_NAME];     // sub-folders of `books`
    uint8_t categories;
} settings_t;

void store_defaults(settings_t *settings);
void store_load_settings(settings_t *settings);
bool store_save_settings(const settings_t *settings);
int store_category(const settings_t *settings, const char *name);      // index, or -1

// "<card>/.nightreader/<name>"
void store_path(char out[PATH_CAP_MAX], const char *name);
// Text files end with a line "end", so a half-written one is recognised and
// the previous copy is used.
FILE *store_read_text(const char *name);
FILE *store_write_text(const char *name);
bool store_commit_text(FILE *file, const char *name);
bool store_line(FILE *file, char *line, size_t size);      // false at the end

// A book is recognised by file name and size, so moving it keeps its place.
void store_book_id(char out[24], const char *name, uint32_t size);
void store_select(const char *name, uint32_t size);
bool store_load_book(book_state_t *state);
bool store_save_book(const book_state_t *state);
int store_progress(const char *name, uint32_t size);    // per mille, or -1 if never opened
