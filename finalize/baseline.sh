#!/bin/bash
set -eu
mkdir -p build/base
git archive 3fe9d39 src asio/api.hpp asio/source.hpp | tar -x -C build/base
x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -Wextra -static -s -I build/base/src -I build/base/asio finalize/input.cpp -o build/input.exe -lavrt -lole32 -luuid -lwinmm -lpsapi
