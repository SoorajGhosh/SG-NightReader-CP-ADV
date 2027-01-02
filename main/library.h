#pragma once
// Folders and files on the SD card. Paths are absolute.
#include "store.h"

typedef struct {
    char *name;
    char *only;             // a folder holding a single book and nothing else: that book's name
    uint32_t size;          // of the file, or of the single book
    int16_t progress;       // per mille, -1 = never opened, -2 = not looked up yet
    int16_t books;          // in a folder, or -1 = not counted yet
    uint16_t place;         // in the user's own order, from 1; 0 = none
    bool folder;
} entry_t;

typedef enum { LIST_FOLDERS = 1, LIST_BOOKS = 2, LIST_PICTURES = 4, LIST_RAW = 8, LIST_SOUNDS = 16 } list_t;

// One folder at a time: sub-folders first, then files, in the user's order, then in natural order.
// `hidden` leaves out the user's categories; it may be NULL.
bool library_open(const char *path, unsigned what, const settings_t *hidden);
void library_close(void);
const char *library_path(void);
unsigned library_count(void);
entry_t *library_entry(unsigned index);
int library_find(const char *name);
void library_swap(unsigned a, unsigned b);
void library_sort_by_name(void);
// Fills in books, only, size and progress. A category never counts as a single book.
void library_look_up(entry_t *entry, bool category);

bool path_join(char out[PATH_CAP_MAX], const char *folder, const char *name);
const char *path_name(const char *path);        // the part after the last slash
void path_parent(char *path);
bool path_exists(const char *path);
uint32_t path_size(const char *path);

unsigned library_books(const char *path, unsigned depth);       // EPUBs in it and `depth` levels below
void library_visit(const char *path, unsigned depth, void (*visit)(const char *path, uint32_t size));
