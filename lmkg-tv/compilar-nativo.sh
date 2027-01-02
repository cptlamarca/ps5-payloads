#!/bin/bash
# O aplicativo nativo (build/PPSA74210, com icone na tela inicial, para o ShadowMountPlus). Precisa do ps5-payload-sdk do pacbrew v0.41.1,
# do clang-18 e da ferramenta do ps5-native-app-boilerplate (GPL-3.0): FERRAMENTA=<ps5-native-tool> LIBC_PRX=<libc.prx>
set -euo pipefail; cd "$(dirname "$0")"; S=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}; FERRAMENTA=${FERRAMENTA:-build/ps5-native-tool}; LIBC_PRX=${LIBC_PRX:-build/libc.prx}; ID=PPSA74210; H=$S/target/user/homebrew; T=$S/target/lib; B=build/n
rm -rf $B; mkdir -p $B; python3 tools/embutir.py src/pagina.html src/pagina.h
C=(clang-18 -target x86_64-sie-ps5 -fvisibility-nodllstorageclass=default -isysroot "$S" -fno-stack-protector -fno-plt -femulated-tls -O2 -ffunction-sections -fdata-sections)
for f in src/*.c nativo/memoria.c nativo/opcionais.c nativo/rede.c nativo/queda.c nativo/endereco.c; do "${C[@]}" -isystem "$S/target/include" -I"$H/include" -std=gnu11 -DNATIVO -Wall -Wextra -Wno-misleading-indentation -Wno-format-truncation -D_GNU_SOURCE -c $f -o $B/$(basename $f).o; done
"${C[@]}" -isystem "$S/target/include" -std=gnu11 -w -DONLY_MSPACES=1 -DMSPACES=1 -DHAVE_MMAP=0 -DHAVE_MORECORE=0 -DUSE_LOCKS=0 -DLACKS_SYS_PARAM_H -Dmalloc_getpagesize=16384 -DMALLOC_ALIGNMENT=16 -c nativo/dlmalloc.c -o $B/dlmalloc.o
for f in app_crt app_cpp_runtime; do "${C[@]}" -isystem "$S/target/include/c++/v1" -isystem "$S/target/include" -std=c++20 -fno-exceptions -fno-rtti -c nativo/$f.cpp -o $B/$f.o; done
L=(); for l in SDL2_ttf SDL2_image SDL2 avfilter avformat avcodec swresample swscale postproc avutil ass harfbuzz freetype fribidi fontconfig expat unibreak x264 curl psl ssl crypto zstd z bz2 png16 jpeg webpdemux webp sharpyuv lzma iconv; do [ -f $H/lib/lib$l.a ] && L+=($H/lib/lib$l.a); done
# so as bibliotecas que um titulo recebe: outra qualquer viraria um ponteiro nulo no console
SYS=(); for l in SceAudioOut SceLibcInternal SceNet SceNetCtl ScePad SceRandom SceSysmodule SceSystemService SceUserService SceVideoOut kernel; do SYS+=($T/lib$l.so); done
W=(); for f in malloc free calloc realloc posix_memalign aligned_alloc pthread_create pipe pipe2 fcntl socket socketpair getaddrinfo; do W+=(--wrap=$f); done
"$S/bin/prospero-lld" --as-needed -T nativo/ps5-pie.ld --eh-frame-hdr --gc-sections --allow-multiple-definition --exclude-libs=ALL --version-script nativo/app-symbols.map "${W[@]}" -e _start -o $B/pie.elf $B/*.o --start-group "${L[@]}" $T/libc.a --end-group "${SYS[@]}"
if command -v llvm-objdump > /dev/null && llvm-objdump -d --no-show-raw-insn $B/pie.elf | grep -qP '\tsyscall'; then echo "ha syscall direto: o PS5 encerraria o aplicativo" >&2; exit 1; fi
$FERRAMENTA link --in $B/pie.elf --out $B/eboot.elf --stub-dir $T --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
python3 - $B/eboot.elf <<'P'
import struct,sys
d=open(sys.argv[1],'rb').read(); n=struct.unpack_from('<H',d,56)[0]; L=[x for x in (struct.unpack_from('<IIQQQQQQ',d,64+56*i) for i in range(n)) if x[0]==1]
if any((x[2]-x[3])%0x4000 for x in L): sys.exit('bloco desalinhado no eboot: o PS5 recusaria o aplicativo')
P
A=build/$ID; rm -rf $A; mkdir -p $A/sce_sys $A/sce_module $A/assets; $FERRAMENTA self --sign --in $B/eboot.elf --out $A/eboot.bin --magic 0x1D3D154F; chmod 755 $A/eboot.bin
cp $LIBC_PRX $A/sce_module/libc.prx; cp assets/* $A/assets/; cp sce_sys/* $A/sce_sys/; cp LICENCAS.txt $A/; $FERRAMENTA self --inspect --file $A/eboot.bin
python3 tools/pacote.py $A build/pacote.bin
PS5_PAYLOAD_SDK=$S "$S/bin/prospero-clang" -O2 -Wall -Wextra -DPACOTE="\"$PWD/build/pacote.bin\"" -I$H/include -o build/instalar-lmkg-tv.elf instalador.c $H/lib/libz.a && "$S/bin/prospero-strip" build/instalar-lmkg-tv.elf
