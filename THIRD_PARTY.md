# Third-party work

| Part | Where | Author | Licence |
|---|---|---|---|
| [cardputer-adv-pocketjs](https://github.com/dj-oyu/cardputer-adv-pocketjs) | `main/epub/`, `tools/make_jpfont.py`; pins and startup sequence in `main/hal/board.c` | dj-oyu | [MIT](third_party/LICENSE-cardputer-adv-pocketjs.txt) |
| [M5Unified](https://github.com/m5stack/M5Unified) | Sound chip registers in `main/hal/board.c` | M5Stack | [MIT](third_party/LICENSE-M5Unified.txt) |
| [NanoSVG](https://github.com/memononen/nanosvg) | `third_party/nanosvg/` | Mikko Mononen | [zlib](third_party/nanosvg/LICENSE.txt) |
| [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) | `third_party/qrcodegen/` | Project Nayuki | MIT, in the files |
| [Preact](https://github.com/preactjs/preact) | Inside the web page, `main/web/page.html.gz` | Jason Miller and others | [MIT](third_party/LICENSE-preact.txt) |
| Shinonome 0.9.11 font | `main/font_latin.h` | /efont/ Electronic Font Open Laboratory | Public domain |

**Changes to the originals:** `epub.c` and `epub.h` have small additions, described in
[docs/CONTEXT.md](docs/CONTEXT.md). The font is a Latin subset with added book punctuation.
The other files in `main/epub/`, `make_jpfont.py`, NanoSVG and the QR code generator are unmodified.

The built firmware also contains [ESP-IDF](https://github.com/espressif/esp-idf) (Apache-2.0) and libraries
that come with it, such as FreeRTOS, FatFs and miniz. Their licences are listed in
[ESP-IDF's copyright notes](https://docs.espressif.com/projects/esp-idf/en/v6.0.1/esp32s3/COPYRIGHT.html).
