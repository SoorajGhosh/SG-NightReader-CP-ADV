#pragma once
// The key sound: a built-in one, played from flash, or the user's own, kept in memory while in use.
#include <stdbool.h>
#include <stddef.h>

enum { BUILTIN_SOUNDS = 2, SOUND_NAME = 96 };
extern const char *const builtin_sounds[BUILTIN_SOUNDS];        // names start with '*', which no file can

// Loads the sound that sound_play() plays. Empty = none; a missing file becomes the first built-in one.
void sound_use(const char *name);
void sound_play(void);                          // from its start, without waiting

// The user's own sounds: /.nightreader/sounds/<name>.raw
void sound_folder(char *out, size_t size);
bool sound_add(const char *path, const char *name);     // a PCM .wav; its first second is used
void sound_remove(const char *name);
