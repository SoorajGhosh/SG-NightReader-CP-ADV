#pragma once
// Small book covers, taken from the EPUBs once and kept in /.nightreader/covers.
#include <stdbool.h>
#include <stdint.h>

enum { TILE_W = 26, TILE_H = 38, COVER_W = 2 * TILE_W, COVER_H = 2 * TILE_H };

typedef enum { COVER_MISSING, COVER_NONE, COVER_READY } cover_state_t;     // NONE: the book has no usable one

cover_state_t cover_state(const char *name, uint32_t size);
uint16_t *cover_load(const char *name, uint32_t size, bool large);          // caller frees; NULL if not READY
// From the book that is open in book.h, which loses its place.
void cover_make(const char *name, uint32_t size);
