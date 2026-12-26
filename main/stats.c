#include "stats.h"
#include <stdlib.h>
#include <string.h>

static struct { stat_t *items; unsigned count, capacity; uint32_t last_opened; } stats;

unsigned stats_count(void) { return stats.count; }
stat_t *stats_at(unsigned index) { return &stats.items[index]; }

static uint32_t hash_name(const char *path) {
    const char *slash = strrchr(path, '/');
    uint32_t hash = 2166136261u;
    for (const char *p = slash ? slash + 1 : path; *p; p++) hash = (hash ^ (uint8_t)*p) * 16777619u;
    return hash;
}

static void forget(unsigned index) {
    free(stats.items[index].path);
    memmove(&stats.items[index], &stats.items[index + 1], (--stats.count - index) * sizeof(stat_t));
}

// Full: drop the record that was opened longest ago. Its saved place stays on the card.
static void make_room(void) {
    unsigned oldest = 0;
    for (unsigned i = 1; i < stats.count; i++) {
        const stat_t *a = stats_at(i), *b = stats_at(oldest);
        if (a->pinned != b->pinned ? b->pinned : a->opened < b->opened) oldest = i;
    }
    forget(oldest);
}

static stat_t *add(stat_t stat, const char *path) {
    if (stats.count >= MAX_STATS) make_room();
    if (stats.count == stats.capacity) {
        stat_t *grown = realloc(stats.items, (stats.capacity + 16) * sizeof(*grown));
        if (!grown) return NULL;
        stats.items = grown;
        stats.capacity += 16;
    }
    stat.path = strdup(path);
    if (!stat.path) return NULL;
    if (stat.opened > stats.last_opened) stats.last_opened = stat.opened;
    stats.items[stats.count] = stat;
    return &stats.items[stats.count++];
}

void stats_load(void) {
    while (stats.count) forget(stats.count - 1);
    stats.last_opened = 0;
    FILE *file = store_read_text("stats");
    if (!file) return;
    char line[PATH_CAP_MAX + 96];
    while (store_line(file, line, sizeof(line))) {
        stat_t stat = {0};
        unsigned long hash, size, opened, seconds, pages, gained;
        unsigned permille, done, pinned;
        int path = 0;
        if (sscanf(line, "%8lx%8lx|%u|%u|%u|%lu|%lu|%lu|%lu|%n", &hash, &size, &permille, &done, &pinned,
                   &opened, &seconds, &pages, &gained, &path) != 9 || !path || line[path] != '/') continue;
        stat = (stat_t){.name_hash = hash, .size = size, .opened = opened, .seconds = seconds, .pages = pages,
                        .gained = gained, .permille = permille > 1000 ? 1000 : permille, .done = done, .pinned = pinned};
        if (!add(stat, line + path)) break;
    }
    fclose(file);
}

bool stats_save(void) {
    FILE *file = store_write_text("stats");
    if (!file) return false;
    fputs("# book|per mille|finished|pinned|opened|seconds|pages|pace|file\n", file);
    for (unsigned i = 0; i < stats.count; i++) {
        const stat_t *s = stats_at(i);
        fprintf(file, "%08lx%08lx|%u|%u|%u|%lu|%lu|%lu|%lu|%s\n", (unsigned long)s->name_hash, (unsigned long)s->size,
                s->permille, s->done, s->pinned, (unsigned long)s->opened, (unsigned long)s->seconds,
                (unsigned long)s->pages, (unsigned long)s->gained, s->path);
    }
    return store_commit_text(file, "stats");
}

stat_t *stats_find(const char *path, uint32_t size) {
    const uint32_t hash = hash_name(path);
    for (unsigned i = 0; i < stats.count; i++)
        if (stats.items[i].name_hash == hash && stats.items[i].size == size) return stats_at(i);
    return NULL;
}

stat_t *stats_find_path(const char *path) {
    for (unsigned i = 0; i < stats.count; i++)
        if (!strcmp(stats.items[i].path, path)) return stats_at(i);
    return NULL;
}

stat_t *stats_record(const char *path, uint32_t size) {
    stat_t *stat = stats_find(path, size);
    if (!stat) return add((stat_t){.name_hash = hash_name(path), .size = size}, path);
    if (strcmp(stat->path, path)) {                 // moved on a PC
        char *copy = strdup(path);
        if (copy) {
            free(stat->path);
            stat->path = copy;
        }
    }
    return stat;
}

void stats_opened(stat_t *stat) { stat->opened = ++stats.last_opened; }

void stats_moved(const char *from, const char *to) {
    const size_t n = strlen(from);
    for (unsigned i = 0; i < stats.count; i++) {
        char *old = stats.items[i].path;
        if (strncmp(old, from, n) || (old[n] && old[n] != '/')) continue;
        char *path = malloc(strlen(to) + strlen(old + n) + 1);
        if (!path) continue;
        strcat(strcpy(path, to), old + n);
        free(old);
        stats.items[i].path = path;
    }
}

static bool before(const stat_t *a, const stat_t *b, bool pins) {
    return pins && a->pinned != b->pinned ? a->pinned : a->opened > b->opened;
}

static unsigned insert(stat_t **out, unsigned count, unsigned limit, stat_t *stat, bool pins) {
    unsigned at = count;
    while (at && before(stat, out[at - 1], pins)) at--;
    if (at >= limit) return count;
    if (count < limit) count++;
    for (unsigned i = count - 1; i > at; i--) out[i] = out[i - 1];
    out[at] = stat;
    return count;
}

unsigned stats_recent(stat_t *out[MAX_RECENT]) {
    unsigned count = 0;
    for (unsigned i = 0; i < stats.count; i++) {
        stat_t *stat = stats_at(i);
        if (stat->pinned || (stat->opened && stat->permille > RECENT_PERMILLE))
            count = insert(out, count, MAX_RECENT, stat, true);
    }
    return count;
}

unsigned stats_pinned(void) {
    unsigned count = 0;
    for (unsigned i = 0; i < stats.count; i++) count += stats.items[i].pinned;
    return count;
}

unsigned stats_reading(stat_t **out) {
    unsigned count = 0;
    for (unsigned i = 0; i < stats.count; i++)
        if (!stats.items[i].done && stats.items[i].permille) count = insert(out, count, stats.count, stats_at(i), false);
    return count;
}

unsigned stats_minutes_left(const stat_t *stat) {
    if (stat->done || stat->seconds < 300 || stat->gained < 2000) return 0;
    return (uint64_t)stat->seconds * (1000 - stat->permille) * 1000 / stat->gained / 60 + 1;
}
