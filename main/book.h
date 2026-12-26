#pragma once
// An open EPUB, laid out into pages of one section (spine item) at a time.
#include "epub.h"
#include <stdbool.h>
#include <stdint.h>

enum {
    PAGE_MARGIN = 6, PAGE_TOP = 3, PAGE_HEIGHT = 114, PAGE_WIDTH = 228,
    MAX_LINES = 8, LINE_BYTES = 120, MAX_SECTIONS = 256
};

typedef struct {
    uint8_t x;
    char text[LINE_BYTES];
} line_t;

typedef struct {
    uint32_t offset, byte;          // characters / raw bytes from the section start
    uint8_t lines;
    uint8_t image_line, image_lines, image_w, image_h;
    char *image;                    // path inside the EPUB, or NULL
    line_t line[MAX_LINES];
} page_t;

typedef struct { uint16_t section; uint32_t offset; } place_t;

epub_result_t book_open(const char *path);
void book_close(void);
bool book_is_open(void);
epub_result_t book_error(void);
unsigned book_sections(void);

void book_set_text_size(unsigned percent);
unsigned book_line_height(void);

// Raw size of every section, for whole-book percentages. Slow: do it once per book.
void book_measure(uint32_t *sizes, void (*progress)(unsigned done, unsigned total));

// Each returns false when there is nowhere to go or the card failed (book_error()).
bool book_goto(place_t place);
bool book_goto_byte(unsigned section, uint32_t byte);
bool book_next(void);
bool book_previous(void);
bool book_section(unsigned section, int direction);

const page_t *book_page(void);
uint32_t book_page_end(void);        // offset of the first character after the page
unsigned book_current_section(void);
// Decodes the page's image to exactly image_w x image_h pixels. Caller frees.
uint16_t *book_image(void);
// The cover at exactly w x h pixels, or NULL. Loses the current place: call it before book_goto().
uint16_t *book_cover(unsigned w, unsigned h);
