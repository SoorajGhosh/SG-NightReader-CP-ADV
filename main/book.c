#include "book.h"
#include "gfx.h"
#include "hal.h"
#include "utf8.h"
#include <stdlib.h>
#include <string.h>

enum {
    LINE_HEIGHT = 14, INDENT = 12, MAX_INSET = 30, HISTORY = 16,
    ORNAMENT_MAX = 110, DASH_MAX_H = 4, IMAGE_MEMO = 48
};

typedef struct { uint32_t key; uint16_t w, h; epub_raster_t format; } image_memo_t;

static struct {
    FILE *file, *image_file;
    epub_t *epub, *images;          // `images` keeps decoding away from the text stream
    epub_result_t error;
    unsigned text_size, section;

    // Text stream of the current section.
    uint32_t next, consumed;
    bool literal, paragraph;
    char carry[LINE_BYTES];         // a word that did not fit on the last line
    size_t carry_len;

    // Pages laid out so far; the last HISTORY of them are kept.
    page_t *pages;
    unsigned current, newest;
    image_memo_t memo[IMAGE_MEMO];
    unsigned memo_next;
} book;

static page_t *page_at(unsigned index) { return &book.pages[index % HISTORY]; }

const page_t *book_page(void) { return page_at(book.current); }
unsigned book_current_section(void) { return book.section; }
bool book_is_open(void) { return book.epub != NULL; }
epub_result_t book_error(void) { return book.error; }
unsigned book_sections(void) { return epub_chapter_count(book.epub); }
unsigned book_line_height(void) { return LINE_HEIGHT * book.text_size / 100; }
void book_set_text_size(unsigned percent) { book.text_size = percent; }

// ---- Images ----------------------------------------------------------------

static epub_t *image_source(const char *path) {
    if (path[0] == 31) return book.epub;    // inline SVG lives in the chapter itself
    if (!book.images && book.image_file) {
        epub_result_t ignored;
        book.images = epub_open(book.image_file, &ignored);
        if (book.images) epub_images_only(book.images);
        else {
            fclose(book.image_file);
            book.image_file = NULL;
        }
    }
    return book.images;
}

static image_memo_t image_info(const char *path) {
    uint32_t key = 2166136261u;
    for (const char *p = path; *p; p++) key = (key ^ (uint8_t)*p) * 16777619u;
    const bool inline_svg = path[0] == 31;
    for (unsigned i = 0; i < IMAGE_MEMO && !inline_svg; i++)
        if (book.memo[i].key == key) return book.memo[i];
    image_memo_t info = {.key = key};
    epub_t *source = image_source(path);
    unsigned w = 0, h = 0;
    if (source && epub_image_info(source, path, &w, &h, &info.format) == EPUB_OK && w <= 8000 && h <= 8000) {
        info.w = w;
        info.h = h;
    }
    if (!inline_svg) book.memo[book.memo_next++ % IMAGE_MEMO] = info;
    return info;
}

typedef struct { uint16_t *pixels; unsigned w, h; const pjpg_info *info; } image_sink_t;

static int image_tile(void *context, unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *rgb) {
    const image_sink_t *sink = context;
    const unsigned source_w = sink->info->preview_width, source_h = sink->info->preview_height;
    if (!source_w || !source_h) return 0;
    // Each source pixel fills the screen pixels it covers, whether shrinking or growing.
    for (unsigned row = 0; row < h; row++) {
        const unsigned top = (y + row) * sink->h / source_h, bottom = (y + row + 1) * sink->h / source_h;
        for (unsigned col = 0; col < w; col++) {
            const uint8_t *p = rgb + 3 * (row * w + col);
            const unsigned left = (x + col) * sink->w / source_w, right = (x + col + 1) * sink->w / source_w;
            for (unsigned ty = top; ty < bottom && ty < sink->h; ty++)
                for (unsigned tx = left; tx < right && tx < sink->w; tx++)
                    sink->pixels[ty * sink->w + tx] = gfx_rgb(p[0], p[1], p[2]);
        }
    }
    return 1;
}

static uint16_t *decode(const char *path, unsigned w, unsigned h) {
    epub_t *source = image_source(path);
    if (!source) return NULL;
    const image_memo_t info = image_info(path);
    image_sink_t sink = {.w = w, .h = h};
    sink.pixels = calloc(sink.w * sink.h, sizeof(*sink.pixels));
    if (!sink.pixels) return NULL;
    unsigned shift = 0;
    while (shift < 3 && (unsigned)(info.w >> (shift + 1)) >= sink.w &&
           (unsigned)(info.h >> (shift + 1)) >= sink.h) shift++;
    epub_set_image_shift(source, shift);
    pjpg_info decoded = {0};
    epub_raster_t format;
    sink.info = &decoded;
    if (epub_preview_image(source, path, image_tile, &sink, &decoded, &format) == EPUB_OK) return sink.pixels;
    free(sink.pixels);
    return NULL;
}

uint16_t *book_image(void) {
    const page_t *page = book_page();
    return page->image ? decode(page->image, page->image_w, page->image_h) : NULL;
}

// The first upright picture near the start is the cover in practice.
uint16_t *book_cover(unsigned w, unsigned h) {
    for (unsigned section = 0; book.epub && section < 3 && section < book_sections(); section++) {
        if (epub_seek_chapter(book.epub, section) != EPUB_OK) continue;
        bool literal;
        uint32_t cp;
        for (unsigned seen = 0; seen < 2000 && (cp = epub_next(book.epub, &literal)); seen++) {
            const char *path = epub_image_path(book.epub);
            if (cp != EPUB_IMAGE || path[0] == 31) continue;        // 31: a drawing, not a file
            const image_memo_t info = image_info(path);
            if (info.w < 100 || info.h < info.w) continue;
            char *copy = strdup(path);
            uint16_t *pixels = copy ? decode(copy, w, h) : NULL;
            free(copy);
            return pixels;
        }
    }
    return NULL;
}

// ---- Layout ----------------------------------------------------------------

static void consume(void) {
    book.paragraph = book.next == '\n';
    book.consumed++;
    book.next = epub_next(book.epub, &book.literal);
}

static uint32_t position(void) {
    uint32_t held = 0;
    for (size_t i = 0; i < book.carry_len; i++) held += !utf8_is_cont(book.carry[i]);
    return book.consumed - held;
}

static bool more_text(void) { return book.next || book.carry_len; }

static void skip_space(void) {
    while (!book.literal && (book.next == ' ' || book.next == '\n')) consume();
}

static bool is_ornament(image_memo_t info) { return info.w <= ORNAMENT_MAX && info.h <= ORNAMENT_MAX; }

// Reserve lines for the image under the cursor. False means it needs a new page.
static bool place_image(page_t *page, unsigned row, unsigned rows, image_memo_t info) {
    const unsigned height = book_line_height();
    unsigned w = info.w, h = info.h;
    if (w > PAGE_WIDTH) h = h * PAGE_WIDTH / w, w = PAGE_WIDTH;
    if (h > rows * height - 2) w = w * (rows * height - 2) / h, h = rows * height - 2;
    const unsigned needed = (h + 2 + height - 1) / height;
    if (page->image || row + needed > rows) return false;
    page->image = strdup(epub_image_path(book.epub));
    page->image_line = row;
    page->image_lines = needed;
    page->image_w = w ? w : 1;
    page->image_h = h ? h : 1;
    return true;
}

static void lay_out_page(page_t *page) {
    free(page->image);
    *page = (page_t){.offset = position(), .byte = epub_chapter_position(book.epub)};
    const unsigned rows = PAGE_HEIGHT / book_line_height();
    bool ornament = false;
    for (unsigned row = 0; row < rows && more_text();) {
        if (!book.carry_len) {
            skip_space();
            if (book.next == EPUB_IMAGE) {
                const image_memo_t info = image_info(epub_image_path(book.epub));
                if (info.w && !is_ornament(info)) {
                    if (!place_image(page, row, rows, info)) break;
                    row += page->image_lines;
                    page->lines = row;
                    ornament = false;
                }
                consume();
                // A small picture alone on its line is a scene break; before text it is decoration.
                const bool alone = !book.next || book.next == '\n' || book.next == EPUB_IMAGE;
                if (info.w && is_ornament(info) && alone && !ornament) {
                    strcpy(page->line[row].text, "*  *  *");
                    page->line[row].x = (LCD_W - gfx_width("*  *  *", 7, book.text_size)) / 2;
                    page->lines = ++row;
                    ornament = true;
                }
                continue;
            }
            if (!book.next) break;
        }

        const epub_text_layout_t style = epub_text_layout(book.epub);
        const unsigned left = style.left < MAX_INSET ? style.left : MAX_INSET;
        const unsigned right = style.right < MAX_INSET ? style.right : MAX_INSET;
        const bool indent = !book.carry_len && book.paragraph && style.align == EPUB_ALIGN_LEFT && !book.literal;
        const int available = PAGE_WIDTH - left - right - (indent ? INDENT : 0);
        char *text = page->line[row].text;
        size_t len = book.carry_len, gap = 0;       // gap: where the last word starts
        memcpy(text, book.carry, len);
        int width = gfx_width(text, len, book.text_size);
        book.carry_len = 0;

        while (book.next && book.next != '\n') {
            uint32_t cp = book.next;
            if (cp == EPUB_IMAGE) {
                const image_memo_t info = image_info(epub_image_path(book.epub));
                if (info.w && !is_ornament(info)) break;
                if (!info.w || info.h > DASH_MAX_H) { consume(); continue; }
                cp = 0x2014;                        // some books draw their dashes
            }
            if (cp == '\t') cp = ' ';
            if (cp == '.' && len >= 4 && !memcmp(text + len - 4, "....", 4)) {
                consume();                          // contents pages: dots up to the page number
                continue;
            }
            char encoded[4];
            const unsigned size = epub_encode(cp, encoded), advance = gfx_advance(cp, book.text_size);
            if (width + (int)advance > available || len + size >= LINE_BYTES) {
                if (cp == ' ') consume();
                else if (gap) {
                    book.carry_len = len - gap;
                    memcpy(book.carry, text + gap, book.carry_len);
                    len = gap;
                }
                break;
            }
            memcpy(text + len, encoded, size);
            len += size;
            width += advance;
            if (cp == ' ' || cp == '-' || cp == 0x2013 || cp == 0x2014) gap = len;
            consume();
        }
        while (len && text[len - 1] == ' ') len--;
        text[len] = 0;
        if (!len && !book.literal && !book.carry_len) continue;
        int x = PAGE_MARGIN + left + (indent ? INDENT : 0);
        const int spare = available - gfx_width(text, len, book.text_size);
        if (style.align != EPUB_ALIGN_LEFT && spare > 0) x += style.align == EPUB_ALIGN_CENTER ? spare / 2 : spare;
        page->line[row].x = x;
        page->lines = ++row;
        ornament = false;
        if (book.literal && book.next == '\n') consume();
    }
    skip_space();
}

uint32_t book_page_end(void) {
    if (book.current < book.newest) return page_at(book.current + 1)->offset;
    return more_text() ? position() : UINT32_MAX;
}

// ---- Navigation ------------------------------------------------------------

static bool start_section(unsigned section) {
    book.section = section;
    book.current = book.newest = 0;
    book.consumed = book.carry_len = 0;
    book.literal = book.paragraph = false;
    book.next = 0;
    book.error = epub_seek_chapter(book.epub, section);
    if (book.error != EPUB_OK) return false;
    book.next = epub_next(book.epub, &book.literal);
    lay_out_page(page_at(0));
    book.error = epub_result(book.epub);
    return book.error == EPUB_OK;
}

static bool lay_out_next(void) {
    if (!more_text()) return false;
    lay_out_page(page_at(++book.newest));
    if (book.newest % 8 == 0) hal_sleep(1);         // let the system breathe on long sections
    book.error = epub_result(book.epub);
    if (book.error != EPUB_OK) return false;
    // Ornaments and blanks at the very end can leave nothing to show.
    if (!page_at(book.newest)->lines && !more_text()) {
        book.newest--;
        return false;
    }
    return true;
}

static bool readable(void) { return book.error == EPUB_OK && page_at(0)->lines; }

// Skip empty or missing sections, but stop at a card error.
bool book_section(unsigned section, int direction) {
    const unsigned from = book.section, count = book_sections();
    for (int s = section; s >= 0 && s < (int)count; s += direction) {
        start_section(s);
        if (book.error == EPUB_IO || book.error == EPUB_MEMORY) return false;
        if (readable()) return true;
    }
    if (from < count) start_section(from);
    return false;
}

bool book_goto(place_t place) {
    if (place.section >= book_sections()) return book_section(0, 1);
    if (!start_section(place.section) || !readable())
        return book.error != EPUB_IO && book.error != EPUB_MEMORY && book_section(place.section, 1);
    while (position() <= place.offset && lay_out_next()) {}
    book.current = book.newest;
    return book.error == EPUB_OK;
}

bool book_goto_byte(unsigned section, uint32_t byte) {
    if (!book_section(section, 1)) return false;
    if (book.section == section)
        while (epub_chapter_position(book.epub) <= byte && lay_out_next()) {}
    book.current = book.newest;
    return book.error == EPUB_OK;
}

bool book_next(void) {
    if (book.current < book.newest || lay_out_next()) {
        book.current++;
        return true;
    }
    if (book.error != EPUB_OK) return false;
    const place_t here = {book.section, book_page()->offset};
    if (book.section + 1 < book_sections() && book_section(book.section + 1, 1)) return true;
    if (book.error == EPUB_OK) book_goto(here);     // already at the end of the book
    return false;
}

bool book_previous(void) {
    if (book.current) {
        const unsigned target = book.current - 1;
        if (target + HISTORY <= book.newest) {
            if (!start_section(book.section)) return false;
            while (book.newest < target && lay_out_next()) {}
        }
        book.current = target;
        return book.error == EPUB_OK;
    }
    if (!book.section) return false;
    const unsigned from = book.section;
    if (!book_section(from - 1, -1) || book.section == from) return false;
    while (lay_out_next()) {}
    book.current = book.newest;
    return book.error == EPUB_OK;
}

// ---- Open and close --------------------------------------------------------

epub_result_t book_open(const char *path) {
    book_close();
    book.section = MAX_SECTIONS;
    book.pages = calloc(HISTORY, sizeof(*book.pages));
    if (!book.pages) return EPUB_MEMORY;
    book.file = fopen(path, "rb");
    if (!book.file) {
        book_close();
        return EPUB_IO;
    }
    epub_result_t result = EPUB_OK;
    book.epub = epub_open(book.file, &result);
    if (!book.epub) book_close();
    else book.image_file = fopen(path, "rb");
    return result;
}

void book_close(void) {
    epub_close(book.epub);
    epub_close(book.images);
    if (book.file) fclose(book.file);
    if (book.image_file) fclose(book.image_file);
    for (unsigned i = 0; book.pages && i < HISTORY; i++) free(book.pages[i].image);
    free(book.pages);
    const unsigned text_size = book.text_size;
    memset(&book, 0, sizeof(book));
    book.text_size = text_size;
}

void book_measure(uint32_t *sizes, void (*progress)(unsigned, unsigned)) {
    const unsigned count = book_sections() < MAX_SECTIONS ? book_sections() : MAX_SECTIONS;
    for (unsigned i = 0; i < count; i++) {
        progress(i, count);
        sizes[i] = epub_seek_chapter(book.epub, i) == EPUB_OK ? epub_chapter_size(book.epub) : 0;
    }
}
