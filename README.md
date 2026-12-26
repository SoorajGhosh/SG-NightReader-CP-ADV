# SG-NightReader

EPUB reader firmware for the M5Stack Cardputer ADV, made for reading in the dark.

![Library, reading page and menu](docs/images/screens.png)

*Screens from the PC simulator.*

## Features

- Ten brightness levels and four colour themes: amber, grey or red on black, and a light "Paper" theme.
- Remembers your place in every book, and up to 50 bookmarks per book.
- Four text sizes, and jumps by percentage or section.
- Shows JPEG, PNG and SVG pictures.
- Turns the screen off after 1 to 10 minutes, or never.

**Limits:** Latin text only (Japanese shows as boxes), no DRM-protected books, no table of contents.

## Install

You need a Cardputer **ADV**, a microSD card and [M5Launcher](https://github.com/bmorcelli/Launcher).

1. Download the `.bin` from this repository's Releases page, or [build it](#build).
2. Copy it to the SD card's `downloads` folder, and your EPUBs to a folder named `ebooks`.
3. In M5Launcher, open **SD > downloads**, pick the file and choose **Install**.

Places and bookmarks are kept on the SD card in `/.nightreader`, so they survive a reinstall. A book is
recognised by its file name and size: moving it keeps your place, renaming it does not.

## Keys

| Key | Reading | Lists |
|---|---|---|
| Right, Down, Enter | Next page | Move; Enter opens |
| Space | Next page | |
| Left, Up | Previous page | Move |
| `-` / `=` | Dimmer / brighter | Same |
| C | Next colour theme | Same |
| B | Add or remove a bookmark | |
| Tab or M | Menu | |
| Del | Return to where the last jump started | Remove the selected bookmark |
| Esc | Library | Back, or up a folder |

The arrows are the `; , . /` keys; Fn is not needed.

## Status

1.0.0 is the first release. The test build before it works on a Cardputer ADV; 1.0.0 differs only in name and
version, and has not been tried on the device yet. See the [changelog](docs/CHANGELOG.md).

## Build

With ESP-IDF 6.0.1:

    idf.py build

The firmware is `build/sg-nightreader.bin`. [docs/BUILDING.md](docs/BUILDING.md) covers the toolchain,
USB install, and testing on a PC or an emulated chip.

## Code

| Path | What is in it |
|---|---|
| `main/` | The reader: screens, page layout, saved state, drawing |
| `main/hal/` | Everything that touches the hardware |
| `main/epub/` | EPUB and image decoding, from cardputer-adv-pocketjs |
| `sim/` | PC simulator, page-layout check and chip emulator |
| `tools/` | Font generator and screenshot sheet |

[docs/CONTEXT.md](docs/CONTEXT.md) explains how it works and why.

## Credits

The EPUB engine and board details come from
[cardputer-adv-pocketjs](https://github.com/dj-oyu/cardputer-adv-pocketjs) by dj-oyu (MIT).
SVG drawing uses [NanoSVG](https://github.com/memononen/nanosvg) by Mikko Mononen (zlib).
The font is Shinonome (public domain). Details are in [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

[MIT](LICENSE). Third-party parts keep their own licences.
