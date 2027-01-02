#pragma once
// The user's own order of a folder, kept as text in order.txt. Folders are paths from the card's root.
// What is not named there follows, sorted by name.
#include <stdbool.h>

// Calls `place` for each name, counting from 1.
void order_read(const char *folder, void (*place)(const char *name, unsigned number));
// `name` gives each name in turn. A count of 0 goes back to sorting by name.
bool order_save(const char *folder, unsigned count, const char *(*name)(unsigned index));
void order_moved(const char *from, const char *to);     // a book or a folder; also renamed
