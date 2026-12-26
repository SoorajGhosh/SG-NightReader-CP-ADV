#pragma once
// One folder of the SD card: sub-folders first, then EPUBs, in natural order.
#include <stdbool.h>
#include <stdint.h>

enum { PATH_CAP_MAX = 320 };

typedef struct {
    char *name;
    uint32_t size;
    int16_t progress;       // per mille, -1 = never opened, -2 = not looked up yet
    bool folder;
} entry_t;

bool library_open(const char *path);
void library_close(void);
const char *library_path(void);
unsigned library_count(void);
entry_t *library_entry(unsigned index);
int library_find(const char *name);
bool library_join(char out[PATH_CAP_MAX], const char *name);
