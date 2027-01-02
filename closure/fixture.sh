#!/bin/bash
set -eu
mkdir -p build/closure/hung
python3 closure/fixture.py
cc=(x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -static -s -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -Isrc)
"${cc[@]}" -Wall -Wextra closure/fault.cpp -o build/closure/fault.exe -lole32 -luuid -lwinmm -lavrt -ladvapi32
"${cc[@]}" -Wall -Wextra build/closure/gui.cpp -o build/closure/gui.exe -lgdi32 -lshell32 -lole32 -luuid -lwinmm -lavrt
"${cc[@]}" -mwindows -municode build/closure/hung.cpp build/finish/CMakeFiles/PianoBridge.dir/src/app.rc.res -o build/closure/hung/PianoBridge.exe -lole32 -luuid -lwinmm -lavrt -lpsapi -ld2d1 -ldwrite -ldwmapi -ladvapi32 -ld3d11 -ldxgi
