#!/bin/bash
# tools/build_linux.sh: the Linux program, build/linux/bumpkins (32-bit x86).
# Wants gcc with -m32 and its 32-bit C library, python3, and a static 32-bit SDL2:
#   SDL2-2.26.5$ cmake -B b -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-m32 -DSDL_SHARED=OFF \
#                -DSDL_TEST=OFF -DSDL_KMSDRM=OFF -DCMAKE_INSTALL_PREFIX=/opt/sdl && cmake --build b -t install
# with the 32-bit headers of X11, Wayland, EGL, PulseAudio, ALSA and udev there. SDL loads them itself when it starts, so the
# program needs nothing but the C library.
#   SDL=/opt/sdl   where that SDL2 is          OPT=-O0   for the game's own code
set -e
cd "$(dirname "$0")/.."
SDL=${SDL:-/opt/sdl} OPT=${OPT:--O0} O=${OBJ:-build/linux/obj} OUT=${OUT:-build/linux/bumpkins} JOBS=${JOBS:-$(nproc)}
PC=third_party/pcrecomp/runtime ACH=third_party/recomp-achievements/sdk
[ -f src/recomp/gen/recomp_dispatch.c ] || { echo "First python3 run_lift.py, with your BEASTS.EXE in game"; exit 1; }
[ -x "$SDL/bin/sdl2-config" ] || { echo "No SDL2 in $SDL (see the head of this script)"; exit 1; }
mkdir -p "$O" "$(dirname "$OUT")"
python3 tools/build_id.py "$O/build_id.h"
VERSION=$(sed -n 's/^project(bumpkins VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)$(sed -n 's/^set(BB_VERSION "${PROJECT_VERSION}\(.*\)").*/\1/p' CMakeLists.txt)
[ "$(cat "$O/version" 2>/dev/null)" = "$VERSION" ] || { rm -f "$O/rt_host.o"; echo "$VERSION" > "$O/version"; }     # the file that says it
export C="gcc -m32 -std=gnu11 -msse2 -mfpmath=sse -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks -fno-pie -fno-stack-protector -g1 \
 -Wall -Werror=implicit-function-declaration -Wno-unknown-pragmas -Wno-return-type -Wno-stringop-truncation -Wno-missing-braces -Wno-parentheses \
 -Wno-pointer-sign -Wno-misleading-indentation -Wno-format-truncation \
 -D_FILE_OFFSET_BITS=64 -DRECOMP_RETADDR=0u -DBB_VERSION=\"$VERSION\" -DRECOMP_FLAT_MEMORY -DRECOMP_LOCAL_REGS \
 -I$O -Isrc/linux/include -Isrc/runtime -Isrc/recomp/gen -I$PC/native32 -I$PC/recomp32 -I$PC -Isrc/linux -I$ACH/include"
export A="gcc -m32 -std=gnu11 -fno-pie -DRC_DISABLE_LUA -I$ACH/include -I$ACH/third_party/rcheevos/include -I$ACH/third_party/rcheevos/src -I$ACH/third_party/cjson"      # achievements: for Linux as it is
job() { echo "$1|$2|$3|$4"; }                 # object | source | its own flags; only what is out of date
want() { [ ! -f "$O/$1.o" ] || [ "$2" -nt "$O/$1.o" ] || [ -n "$(find src/linux src/runtime src/recomp/gen "$O/build_id.h" -name '*.h' -newer "$O/$1.o" | head -1)" ]; }
{
    for f in src/runtime/*.c; do n=rt_$(basename $f .c); want $n $f && job $n $f "-O2 -malign-double"; done
    for f in src/linux/*.c; do n=$(basename $f .c); want $n $f && job $n $f "-O2 $("$SDL/bin/sdl2-config" --cflags)"; done
    want present $PC/present/present.c && job present $PC/present/present.c "-O2 -D_CRT_SECURE_NO_WARNINGS -include lx_fopen.h"
    want trace $PC/recomp32/recomp_trace.c && job trace $PC/recomp32/recomp_trace.c -O2
    for f in src/recomp/gen/recomp_*.c; do n=$(basename $f .c); [ $n != recomp_part ] && want g_$n $f && job g_$n $f "$OPT -w"; done
    for f in $ACH/src/*.c $ACH/third_party/cjson/cJSON.c $ACH/third_party/rcheevos/src/{runtime,util}/*.c; do n=ach_$(basename $f .c); want $n $f && job $n $f "-O2 -w" lib; done
    true
} | O=$O xargs -r -d '\n' -P "$JOBS" -I{} bash -c 'IFS="|" read -r n f x lib <<< "$1"; c=$C; [ -z "$lib" ] || c=$A; $c $x -c $f -o $O/$n.tmp && mv $O/$n.tmp $O/$n.o' _ {}
# Above the game's own addresses, and never moved: its pointers are 32-bit and its image lies at 0x400000.
gcc -m32 -no-pie -Wl,-Ttext-segment=0x60000000 -Wl,-z,noexecstack -o "$OUT" "$O"/*.o "$SDL/lib/libSDL2.a" -lm -ldl -lpthread -lrt
strip -o "$OUT.small" "$OUT"
ls -l "$OUT" "$OUT.small"
