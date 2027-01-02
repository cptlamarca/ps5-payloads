#!/bin/sh
# Compila para o PS5 com o ps5-payload-sdk do pacbrew v0.41.1 (SDL2, FFmpeg e curl ja vem nele):
#   PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk ./compilar-ps5.sh
set -e; cd "$(dirname "$0")"; : "${PS5_PAYLOAD_SDK:=/opt/ps5-payload-sdk}"; export PS5_PAYLOAD_SDK; H=$PS5_PAYLOAD_SDK/target/user/homebrew; mkdir -p build
python3 tools/embutir.py src/pagina.html src/pagina.h
L=""; for l in SDL2_ttf SDL2_image SDL2 avfilter avformat avcodec swresample swscale postproc avutil ass harfbuzz freetype fribidi fontconfig expat unibreak x264 curl psl ssl crypto zstd z bz2 png16 jpeg webpdemux webp sharpyuv lzma iconv; do [ -f $H/lib/lib$l.a ] && L="$L $H/lib/lib$l.a"; done
"$PS5_PAYLOAD_SDK/bin/prospero-clang" -std=gnu11 -O2 -Wall -Wextra -Wno-misleading-indentation -Wno-format-truncation -I$H/include -o build/eboot.elf src/*.c -Wl,--wrap=pthread_create -Wl,--gc-sections -Wl,--start-group $L -Wl,--end-group -lSceVideoOut -lSceUserService -lSceSystemService -lSceKeyboard -lSceImeDialog -lSceAudioOut -lScePad -lSceNet -lSceNetCtl
"$PS5_PAYLOAD_SDK/bin/prospero-strip" build/eboot.elf
P=build/LmkgTV; rm -rf $P; mkdir -p $P/sce_sys $P/assets; cp build/eboot.elf $P/; cp sce_sys/icon0.png $P/sce_sys/; cp assets/* $P/assets/; cp LICENCAS.txt $P/; chmod 755 $P/eboot.elf
