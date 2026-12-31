#!/bin/bash
# Compiles and runs the BoardLibrary unit tests (folder management, recursive
# scanning, persistence, search and sorting) with lightweight detection stubs.
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$(dirname "$0")"
SDL_CFLAGS="$(sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null || echo '-I/ucrt64/include/SDL2')"
EXTRA=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) EXTRA="-static" ;; esac
g++ -std=c++17 -O1 $EXTRA -DWITH_STD_FILESYSTEM -DSDL_MAIN_HANDLED \
    -I"$ROOT/src/openboardview" $SDL_CFLAGS \
    test_library.cpp "$ROOT/src/openboardview/BoardLibrary.cpp" "$ROOT/src/openboardview/I18n.cpp" \
    -o test_library.exe
./test_library.exe
if command -v python >/dev/null 2>&1; then python check_i18n.py; fi
