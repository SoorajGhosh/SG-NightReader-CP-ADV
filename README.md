# SG-NightReader

![SG-NightReader: your EPUB library, made for the dark](docs/images/cover.png)

EPUB reader firmware for the M5Stack Cardputer ADV, made for reading in the dark.
[All screens](#screens) | [Install](#install) | [Keys](#keys) | [M5Burner page](https://burner.m5stack.com/9KSCH5)

## Features

- A home screen with four icons: Recent, Books, Stats and Settings. Your last book is at the top: Up
  and Enter, or Space, opens it.
- **Books:** one main folder of your choice, shown as a grid of covers or a list. Add, rename and sort
  folders, and move books into categories or series, on the device.
- **Recent:** your last three books past 1%, with pins.
- **Stats:** time, pages and progress for every book and series, and roughly how long is left.
- **Themes:** six presets (Kookie, Pikuu, Argo, Zen, Neo and Retro) with their own backgrounds, or your
  own colours for the page and the menus. Each can show one of 24 built-in pictures instead, or a picture from the card.
- **Key sounds:** a water droplet, a soft ting or your own `.wav`, in the menus, while reading, both or off.
- **Settings:** ten brightness levels, four text sizes, and a screen-off timer.
- Remembers your place in every book, and up to 50 bookmarks per book.
- Jumps by percentage or section, and shows JPEG, PNG and SVG pictures.

**Limits:** Latin text only (Japanese shows as boxes), no DRM-protected books, no table of contents.

## Install

You need a Cardputer **ADV**, a microSD card and [M5Launcher](https://github.com/bmorcelli/Launcher).

1. Download the `.bin` from this repository's Releases page, or [build it](#build).
2. Copy it to the SD card's `downloads` folder, and your EPUBs to any one folder, such as `Books`.
3. In M5Launcher, open **SD > downloads**, pick the file and choose **Install**.

Places and bookmarks are kept on the SD card in `/.nightreader`, so they survive a reinstall. A book is
recognised by its file name and size: moving it keeps your place, renaming it does not.

## Organise your books

The first start asks for your books folder. Any layout works, but this one gives the best stats:

    Books/
      Dracula.epub          a single book
      Emma/Emma.epub        a book in its own folder
      Oz/Oz 01.epub ...     a series: one folder, numbered files
      Sci-Fi/               a category: holds books and series

Categories are ordinary folders that you mark as such, under **Books > Categories**. For your own background,
pick any `.jpg` or `.png` on the card in **Settings > Theme > Picture**, in the **Picture** row.
For your own key sound, pick a `.wav` in **Settings > Sound**. Its first second is used.

## Keys

| Key | Reading | Elsewhere |
|---|---|---|
| Right, Down, Enter | Next page | Move or change; Enter opens |
| Space | Next page | On the home screen: resume your book |
| Left, Up | Previous page | Move or change |
| `-` / `=` | Dimmer / brighter | Same |
| C | Next theme | Next theme |
| B | Add or remove a bookmark | |
| V | | Books: grid or list |
| Tab | Menu | Options for the selected book, folder or category |
| Del | Return to where the last jump started | Remove the selected bookmark, picture or sound |
| Esc | Close the book | Back |

The arrows are the `; , . /` keys; Fn is only needed for them while typing a name.
Aa gives capitals.

## Screens

![Every screen: library, reading and stats, themes, and settings](docs/images/screens.png)

*From the PC simulator, with made-up covers.*

## Status

1.1.1 works on a Cardputer ADV. See the [changelog](docs/CHANGELOG.md).

## Build

With ESP-IDF 6.0.1:

    idf.py build

The firmware is `build/sg-nightreader.bin`. [docs/BUILDING.md](docs/BUILDING.md) covers the toolchain,
USB install, and testing on a PC or an emulated chip.

## Code

| Path | What is in it |
|---|---|
| `main/` | Page layout, saved data and drawing; the screens are the `ui_*.c` files |
| `main/hal/` | Everything that touches the hardware |
| `main/epub/` | EPUB and image decoding, from cardputer-adv-pocketjs |
| `sim/` | PC simulator, page-layout check and chip emulator |
| `tools/` | Generators for the font, the backgrounds and the key sounds, and the screenshot sheet |

[docs/CONTEXT.md](docs/CONTEXT.md) explains how it works and why.

## Credits

The EPUB engine and board details come from
[cardputer-adv-pocketjs](https://github.com/dj-oyu/cardputer-adv-pocketjs) by dj-oyu (MIT).
SVG drawing uses [NanoSVG](https://github.com/memononen/nanosvg) by Mikko Mononen (zlib).
The sound chip's settings come from [M5Unified](https://github.com/m5stack/M5Unified) by M5Stack (MIT).
The font is Shinonome (public domain). Details are in [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

[MIT](LICENSE). Third-party parts keep their own licences.
