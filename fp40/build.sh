#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
for t in "$@";do
 x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -Wextra -static -s -Wl,--no-insert-timestamp -I build -I src -I fp40 fp40/$t.cpp -o build/$t.exe -lavrt -lole32 -luuid -lwinmm -lpsapi -lsetupapi -lksuser -lksguid -ladvapi32
done
