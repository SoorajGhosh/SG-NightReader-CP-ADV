#!/bin/bash
# Runs the reader on an emulated ESP32-S3 with real memory limits (no display, keyboard or SD).
# Usage, with ESP-IDF exported and qemu-xtensa installed:
#   bash sim/qemu/run.sh BOOK.epub|BOOKS_FOLDER [seconds] [KEYS]
# While the Wi-Fi screen is open (key w), the page is on http://127.0.0.1:8081 with code 123456.
set -e
here=$(cd "$(dirname "$0")" && pwd); project=$here/../..; book=$(realpath "$1"); seconds=${2:-60}; keys=$3
work=${QEMU_WORK:-/tmp/nightreader-qemu}; rm -rf "$work/vol"; mkdir -p "$work/vol/ebooks/books"
cp -r "$project"/{main,third_party,CMakeLists.txt,partitions.csv,sdkconfig.defaults} "$work"
cd "$work"
{ [ -z "$keys" ] || echo "#define KEYS \"$keys\""; cat "$here/board.c"; } > main/hal/board.c
cp "$here/wifi.c" main/hal/wifi.c
if [ -d "$book" ]; then cp -r "$book"/* vol/ebooks/; else cp "$book" vol/ebooks/books/book.epub; fi
sed -i 's/esp_adc esp_app_format esp_timer/esp_app_format esp_timer wear_levelling esp_eth/' main/CMakeLists.txt
sed -i 's/CONSOLE_USB_SERIAL_JTAG/CONSOLE_UART_DEFAULT/' sdkconfig.defaults
printf 'CONFIG_ETH_USE_OPENETH=y\nCONFIG_ETH_OPENETH_DMA_RX_BUFFER_NUM=16\n' >> sdkconfig.defaults
echo 'storage,data,fat,0x190000,0x600000' >> partitions.csv
echo 'fatfs_create_spiflash_image(storage vol FLASH_IN_PROJECT)' >> CMakeLists.txt
idf.py build > build.log 2>&1 || { tail -30 build.log; exit 1; }
cd build
python -m esptool --chip esp32s3 merge-bin -o flash.bin --flash-mode dio --flash-size 8MB --pad-to-size 8MB \
    0x0 bootloader/bootloader.bin 0x8000 partition_table/partition-table.bin 0x10000 sg-nightreader.bin 0x190000 storage.bin > /dev/null
timeout "$seconds" qemu-system-xtensa -nographic -machine esp32s3 -nic user,model=open_eth,hostfwd=tcp:127.0.0.1:8081-:80 -drive file=flash.bin,if=mtd,format=raw \
    -global driver=timer.esp32s3.timg,property=wdt_disable,value=true | tee run.log || true
grep -q "SCRIPT DONE" run.log && ! grep -qE "Guru|abort\(\)|Backtrace" run.log && echo PASS || { echo FAIL; exit 1; }
