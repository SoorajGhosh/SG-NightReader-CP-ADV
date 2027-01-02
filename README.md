# SG-NightReader

![SG-NightReader: your EPUB library, made for the dark](docs/images/cover.png)

EPUB reader firmware for the M5Stack Cardputer ADV, made for reading in the dark.
[All screens](#screens) | [Install](#install) | [Keys](#keys) | [M5Burner page](https://burner.m5stack.com/9KSCH5)

## Features

- A home screen with five icons: Recent, Books, Upload, Stats and Settings. Your last book is at the top: Up
  and Enter, or Space, opens it.
- **Books:** one main folder of your choice, shown as a grid of covers or a list. Add, rename and sort
  folders, move books into categories or series, and put a series in your own order, on the device.
  Long titles roll, so you can read them to the end.
- **Books over Wi-Fi:** scan a QR code and add EPUBs from a phone or computer, make folders, and put a series
  together. It uses your Wi-Fi, or makes its own.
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

Books are sorted by name. For your own order, press **O** in a folder: **Enter** picks a book up, **Up** and **Down**
move it, **Enter** puts it down, and **Esc** saves. **Tab** goes back to sorting by name.

## Add books over Wi-Fi

1. Open **Upload** on the home screen, or press **W**. The first time, pick your network and type its password,
   or choose **Make my own Wi-Fi** if there is no router. Only 2.4 GHz networks work.
2. On a phone or computer on the same Wi-Fi, scan the QR code, or open the address and type the 6-digit code.
3. **Add books**, or drop files and whole folders on the page. Books that look like a series can go into one folder
   with one click. **Organise** moves books and folders, renames folders and deletes empty ones.
4. Press **Esc** on the Cardputer when you are done. Wi-Fi also goes off after 15 minutes without use.

Books are never deleted or replaced from the page. The code is new each time. The page is not encrypted, so use it on
a network you trust. Wi-Fi passwords are kept as plain text on the SD card, in `/.nightreader/wifi.txt`.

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
| O | | In a folder: put it in your own order |
| W | | Home and Books menu: upload books over Wi-Fi |
| Tab | Menu | Options for the selected book, folder or category |
| Del | Return to where the last jump started | Remove the selected bookmark, picture or sound |
| Esc | Close the book | Back |

The arrows are the `; , . /` keys; Fn is only needed for them while typing.
Aa gives capitals.

## Screens

![Every screen: library, uploads, reading and stats, themes, and settings](docs/images/screens.png)

*From the PC simulator, with made-up covers.*

## Status

1.2.0 works on a Cardputer ADV. See the [changelog](docs/CHANGELOG.md).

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
| `web/` | The page for adding books over Wi-Fi. After a change: `npm ci && npm run build` in that folder |
| `sim/` | PC simulator, page-layout check and chip emulator |
| `tools/` | Generators for the font, the backgrounds and the key sounds, and the screenshot sheet |

[docs/CONTEXT.md](docs/CONTEXT.md) explains how it works and why.

## Credits

The EPUB engine and board details come from
[cardputer-adv-pocketjs](https://github.com/dj-oyu/cardputer-adv-pocketjs) by dj-oyu (MIT).
SVG drawing uses [NanoSVG](https://github.com/memononen/nanosvg) by Mikko Mononen (zlib).
The sound chip's settings come from [M5Unified](https://github.com/m5stack/M5Unified) by M5Stack (MIT).
The QR code comes from [Project Nayuki](https://www.nayuki.io/page/qr-code-generator-library) (MIT), and the web page
uses [Preact](https://github.com/preactjs/preact) (MIT). The font is Shinonome (public domain). Details are in [THIRD_PARTY.md](THIRD_PARTY.md).

## Licence

[MIT](LICENSE). Third-party parts keep their own licences.
