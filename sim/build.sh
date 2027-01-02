#!/bin/bash
# Builds the PC tests. Needs gcc, zlib and libjpeg
# (Ubuntu: apt install build-essential zlib1g-dev libjpeg-dev).
#   bash sim/build.sh
#   sim/out/sim SD_FOLDER SHOT_DIR KEYS      drive the UI (key letters are in sim.c)
#   sim/out/soak 100 /path/to/*.epub         check layout of whole books at 100% text
set -e
cd "$(dirname "$0")"
mkdir -p out
main=../main
version=$(sed -n 's/.*PROJECT_VER "\(.*\)".*/\1/p' ../CMakeLists.txt)
include="-I$main -I$main/hal -I$main/epub -I$main/web -I../third_party/qrcodegen"
decoders=$(printf "$main/epub/%s.c " epub epub_css epub_png epub_svg pjpg_detail pjpg_preview)
libs="-lz -lm -ljpeg"
gcc -O1 -g -w -fsanitize=address,undefined -DSHARE_PORT=8080 -DVERSION=\"$version\" $include sim.c jpeg.c $main/{ui,ui_parts,ui_home,ui_stats,ui_books,ui_browse,ui_order,ui_settings,ui_theme,ui_pictures,ui_sound,ui_files,ui_share,share,http,ui_reader,book,library,order,store,stats,theme,covers,picture,sound,gfx}.c $main/web/page.S ../third_party/qrcodegen/qrcodegen.c $decoders $libs -lpthread -o out/sim
gcc -O2 -w $include soak.c jpeg.c $main/{book,gfx}.c $decoders $libs -o out/soak
