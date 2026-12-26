# SG-NightReader: context

Read this first. Keep it true: rewrite it, do not append to it.

## Goal

A firmware that only reads EPUBs, comfortable in the dark. It is made for long novels in English,
with or without pictures. It opens `/ebooks` on the SD card first, if that folder exists.

## Status

Version 1.0.0. The last test build works well on a Cardputer ADV, installed with M5Launcher. 1.0.0 is that
build with a new name and version; it has not been tried on the device yet.
Not individually confirmed: battery percentage, screen-off timer, and whether level 1 is dark enough.

## How it works

One task runs `ui_step()` in a loop: read keys, run timers, redraw if something changed, sleep 10 ms.

| File | Responsibility |
|---|---|
| `main/main.c` | Starts the task, shows startup steps and errors |
| `main/ui.c` | Screens, keys, themes, brightness, when to save |
| `main/book.c` | Turns one section of an EPUB into pages; images |
| `main/store.c` | Settings and per-book state on the SD card |
| `main/library.c` | Folder listing |
| `main/gfx.c` | Text and boxes, drawn in 27-row strips |
| `main/hal/hal.h` | The only interface to hardware. `board.c` is the device, `sim/` the PC |
| `main/epub/` | EPUB, CSS, JPEG, PNG and SVG decoding, from cardputer-adv-pocketjs |

`main/epub/epub.c` differs from upstream: an images-only mode, JPEG scaling, and three accessors
(marked "SG-NightReader additions", plus small edits in `zip_restore` and `epub_preview_image`).

## Decisions

| Decision | Why |
|---|---|
| State lives in `/.nightreader` on the SD card, not NVS | Survives reinstalls; Launcher shares NVS. The name predates the rename: changing it loses every saved place |
| A book is identified by file name and size | Moving a file keeps its place. Renaming it does not |
| Places are character offsets, not page numbers | They survive a change of text size |
| Sections are always laid out from their start | Page breaks are the same every time. The last 16 pages are kept, so paging back is quick |
| A second EPUB handle decodes images | Otherwise each picture means decompressing the chapter again |
| Images up to 110 x 110 px become `* * *` | In the books tested they are scene-break ornaments |
| The font is embedded in the app | Launcher drops custom partitions |
| File names are shown, not EPUB titles | Volumes of a series often share one title |
| Light on first, then startup steps on screen | The first test build failed as a silent black screen |
| Saves go to a `.tmp` file, then replace the old one | Losing power mid-save leaves a good copy |

Changing `settings_t` or `book_state_t` in `store.h` changes their size, so old files are ignored:
**every saved place and bookmark would be lost.** Add a migration first.

## Known limits

- English and other Latin text only; Japanese shows as boxes.
- "Section" means a file inside the EPUB, not always a chapter. There is no table of contents.
- 50 bookmarks per book, 400 entries per folder. No DRM.
- Percentages use per-section sizes for the first 256 sections only.

## Next

Ideas, none decided:

- Lower the backlight below 33% in small steps, tested on the device. M5GFX goes to
  about 6% and M5Launcher stops at 33%; the first test build started
  at 7% and showed a black screen, cause unproven.
- Chapter names from the EPUB's table of contents.
- Text search, bold and italics, key repeat.
