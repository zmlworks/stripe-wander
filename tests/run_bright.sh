#!/bin/sh
# The brightness worker against a fake monitor: llvm-mingw build, run under Wine (or copy the exe to Windows).
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
MINGW="${MINGW:-/home/box/tools/llvm-mingw-20261104-ucrt-ubuntu-22.04-x86_64}"
WINE=${WINE:-/home/box/tools/wine-11.22-amd64-wow64/bin/wine}
export PATH="$MINGW/bin:$PATH" WINEPREFIX=${WINEPREFIX:-$HOME/.wine-st} WINEDEBUG=-all
x86_64-w64-mingw32-gcc -Wall -Wextra -Werror -O2 -o build/test_bright.exe tests/test_bright.c src/logic.c -lm -luser32
timeout 60 xvfb-run -a "$WINE" build/test_bright.exe
