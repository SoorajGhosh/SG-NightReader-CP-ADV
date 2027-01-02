# Building and testing

## Toolchain

ESP-IDF **6.0.1**. Built on Linux; Windows is untested (use Espressif's installer or WSL).

    git clone -b v6.0.1 --recursive --shallow-submodules https://github.com/espressif/esp-idf
    cd esp-idf && ./install.sh esp32s3 && . ./export.sh

## Build and install

    idf.py build

- **With M5Launcher (keeps other apps):** copy `build/sg-nightreader.bin` to the SD card's `downloads`
  folder and install it. Use this file, not a merged flash image.
- **Over USB:** `idf.py flash monitor`. This replaces everything on the device, Launcher included.

Delete `sdkconfig` after editing `sdkconfig.defaults`, or the change is ignored.

## Test without the device

On Linux or WSL:

| Test | Command | Finds |
|---|---|---|
| Simulator | `bash sim/build.sh`, then `sim/out/sim SD_FOLDER SHOT_DIR KEYS` | UI bugs, memory errors; saves screenshots |
| Layout check | `sim/out/soak 100 books/*.epub` | Lost text, wrong pages |
| Emulator | `bash sim/qemu/run.sh BOOK.epub` (or a folder of books) | Crashes and memory limits on the real CPU |

The emulator needs `idf_tools.py install qemu-xtensa` and, on Ubuntu, `libslirp0`. It cannot emulate the
display, keyboard, SD card or battery reading, so changes to `main/hal/board.c` must be tried on the device.

## The web page

`web/` holds the page for adding books over Wi-Fi. `npm ci && npm run build` there packs it into
`main/web/page.html.gz`, which is part of the repository, so the firmware builds without Node.

To try it without the device, run `SERVE=1 sim/out/sim SD_FOLDER SHOT_DIR wEpasswordE` (the network and its password
are made up, see `sim/sim.c`) and open `http://localhost:8080` with the code 123456. Later runs only need the key `w`.
`npm run dev` uses that server too.
