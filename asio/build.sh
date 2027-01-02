#!/bin/bash
set -eu
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
mkdir -p build
for a in "$@";do
 x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -Wextra -static -s -Wl,--no-insert-timestamp -I build/ref/src -I build -I asio -I build/ref/fp40 asio/$a.cpp -o build/$a.exe -lavrt -lole32 -luuid -lwinmm -lpsapi
done
