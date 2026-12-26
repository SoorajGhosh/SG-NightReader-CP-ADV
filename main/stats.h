#pragma once
// What has been read: one record per opened book, kept as text in stats.txt.
// Totals are added up from these when a screen needs them.
#include "store.h"

typedef struct {
    uint32_t name_hash, size;       // together they identify the book, as in store.h
    uint32_t opened;                // order of opening; 0 = not in Recent
    uint32_t seconds, pages;
    uint32_t gained;                // millionths of the book read page by page, for the pace
    uint16_t permille;
    bool done, pinned;
    char *path;                     // from the card's root
} stat_t;

enum { MAX_STATS = 300, MAX_RECENT = 3, RECENT_PERMILLE = 10, DONE_PERMILLE = 990 };

void stats_load(void);
bool stats_save(void);
unsigned stats_count(void);
stat_t *stats_at(unsigned index);
stat_t *stats_find(const char *path, uint32_t size);
stat_t *stats_find_path(const char *path);
// Finds or adds the record; NULL only without memory.
stat_t *stats_record(const char *path, uint32_t size);
void stats_opened(stat_t *stat);                    // puts it first in Recent
void stats_moved(const char *from, const char *to); // a file, or a folder with books in it
// Pinned books first, then the last opened ones past 1%.
unsigned stats_recent(stat_t *out[MAX_RECENT]);
unsigned stats_pinned(void);
// Last opened first. `out` needs stats_count() places.
unsigned stats_reading(stat_t **out);
unsigned stats_minutes_left(const stat_t *stat);    // 0 = too early to say
