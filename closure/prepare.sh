#!/bin/bash
set -eu
mkdir -p build/closure/old
git archive 3fe9d39 src asio/api.hpp asio/source.hpp|tar xf - -C build/closure/old
python3 closure/power.py
x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -static -s -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -Ibuild/closure/old/src -Ibuild/closure/old/asio build/closure/power.cpp -o build/closure/power.exe -lavrt -lole32 -luuid -lwinmm -lpsapi
x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -static -s -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 closure/load.cpp -o build/closure/load.exe
