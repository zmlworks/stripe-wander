#!/bin/sh
# StripeWander - Windows x64 build with llvm-mingw (same toolchain as the other zmlworks tools)
set -eu
cd "$(dirname "$0")"
mkdir -p build
MINGW="${MINGW:-/home/box/tools/llvm-mingw-20261104-ucrt-ubuntu-22.04-x86_64}"
export PATH="$MINGW/bin:$PATH"
CC=x86_64-w64-mingw32-gcc
CFLAGS="-Os -Wall -Wextra -Werror -Wno-missing-field-initializers -municode -mwindows -s -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables"
x86_64-w64-mingw32-windres -O coff -I src -i src/app.rc -o build/app.res.o
$CC $CFLAGS -Wl,--gc-sections -static-libgcc -o build/StripeWander.exe src/main.c src/logic.c src/bright.c build/app.res.o \
    -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -ldwmapi -ld2d1 -ldwrite -luuid -ldxva2
rm -f build/app.res.o
ls -l build/StripeWander.exe
