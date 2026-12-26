// Checks page layout over whole books: nothing lost, pages repeatable both ways.
#include "book.h"
#include "gfx.h"
#include "hal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void hal_sleep(unsigned ms) { (void)ms; }

static uint32_t hash_page(void) {
    uint32_t h = 2166136261u;
    const page_t *p = book_page();
    for (unsigned i = 0; i < p->lines; i++)
        for (const char *s = p->line[i].text; *s; s++) h = (h ^ (uint8_t)*s) * 16777619u;
    return h ^ p->offset * 31u ^ book_current_section() << 24;
}
// Letters and digits only: spacing, dashes and ornaments legitimately change.
static void letters(uint64_t *h, unsigned long *n, const char *s) {
    for (; *s; s++) if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9'))
        *h = (*h ^ (uint8_t)*s) * 1099511628211ull, ++*n;
}
int main(int argc, char **argv) {
    int bad = 0;
    book_set_text_size(atoi(argv[1]));
    for (int a = 2; a < argc; a++) {
        if (book_open(argv[a])) { printf("OPEN FAILED %s\n", argv[a]); bad++; continue; }
        const char *name = strrchr(argv[a], '/') + 1;
        // The raw stream, straight from the engine.
        uint64_t want = 0, got = 0; unsigned long want_n = 0, got_n = 0;
        FILE *f = fopen(argv[a], "rb"); epub_result_t r; epub_t *e = epub_open(f, &r);
        for (unsigned c = 0; c < epub_chapter_count(e); c++) {
            if (epub_seek_chapter(e, c)) continue;
            bool lit; for (uint32_t cp; (cp = epub_next(e, &lit));) if (cp < 128) letters(&want, &want_n, (char[]){cp, 0});
        }
        epub_close(e); fclose(f);
        // Forward through every page.
        unsigned n = 0, cap = 40000, images = 0, wide = 0; uint32_t *seen = malloc(cap * 4);
        place_t *places = malloc(cap * sizeof(*places));
        if (!book_goto((place_t){0, 0})) { printf("GOTO FAILED %s\n", name); bad++; continue; }
        do {
            const page_t *p = book_page();
            for (unsigned i = 0; i < p->lines; i++) {
                letters(&got, &got_n, p->line[i].text);
                wide += p->line[i].x + gfx_width(p->line[i].text, strlen(p->line[i].text), atoi(argv[1])) > LCD_W;
            }
            images += p->image != NULL;
            if (n == cap) { puts("too many pages"); return 1; }
            places[n] = (place_t){book_current_section(), p->offset}; seen[n++] = hash_page();
        } while (book_next());
        bool same_end = hash_page() == seen[n - 1];
        // Backward from the end, crossing the page history many times.
        unsigned back = n - 1, mismatch = 0, steps = 0, limit = 400;
        while (back && steps++ < limit && book_previous()) mismatch += hash_page() != seen[--back];
        // Reopen at saved places.
        unsigned wrong = 0;
        for (unsigned i = 0; i < 12; i++) { unsigned k = (n - 1) * i / 11; book_goto(places[k]); wrong += hash_page() != seen[k]; }
        const bool ok = want == got && same_end && !mismatch && !wrong && !wide;
        bad += !ok;
        printf("%s %-32.32s pages=%u images=%u letters=%lu/%lu end=%d back=%u wrong=%u wide=%u\n", ok ? "ok " : "BAD", name, n, images, got_n, want_n, same_end, mismatch, wrong, wide);
        free(seen); free(places); book_close();
    }
    printf("problems: %d\n", bad);
    return bad;
}
