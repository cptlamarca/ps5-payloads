#!/bin/sh
# compila para o PC, com a janela simulada
cd "$(dirname "$0")" && python3 tools/embutir.py src/pagina.html src/pagina.h && ${CC:-gcc} -std=gnu11 -g ${OPT:--O2} -Wall -Wextra -Wno-misleading-indentation -Wno-format-truncation -DTESTE -D_GNU_SOURCE $SAN src/*.c -o build/lmkg-tv-pc $(pkg-config --cflags --libs sdl2 SDL2_ttf SDL2_image libcurl libavformat libavcodec libavfilter libswscale libswresample libavutil) -lm -pthread -rdynamic
