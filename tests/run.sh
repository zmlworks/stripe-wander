#!/bin/sh
# Unit tests for the pattern maths (any Linux/macOS with a C compiler).
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
cc -Wall -Wextra -O2 -o build/test_logic tests/test_logic.c src/logic.c -lm
build/test_logic
