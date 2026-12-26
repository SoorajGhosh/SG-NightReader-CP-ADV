#pragma once
// Settings and per-book state, kept on the SD card in /.nightreader so they
// survive reinstalling the firmware.
#include "book.h"

enum { MAX_MARKS = 50, MARK_TEXT = 40 };

typedef struct {
    uint32_t offset;
    uint16_t section, permille;
    char text[MARK_TEXT];
} mark_t;

typedef struct {
    mark_t last;                        // first, so a listing can read just this
    uint16_t sections, mark_count;
    uint32_t sizes[MAX_SECTIONS];
    mark_t marks[MAX_MARKS];
} book_state_t;

typedef struct {
    uint8_t brightness, theme, text_size, screen_off;
    char last_path[320], last_title[96];
} settings_t;

void store_load_settings(settings_t *settings);
bool store_save_settings(const settings_t *settings);

// A book is recognised by file name and size, so moving it keeps its place.
void store_select(const char *name, uint32_t size);
bool store_load_book(book_state_t *state);
bool store_save_book(const book_state_t *state);
int store_progress(const char *name, uint32_t size);    // per mille, or -1 if never opened
