#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
export OPENBLAS_NUM_THREADS=1
mkdir -p build
bash finalize/baseline.sh
bash finalize/filters.sh
cxx=x86_64-w64-mingw32-g++-posix
flags=(-O3 -std=c++20 -static -s -DNOMINMAX -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE -Isrc)
"$cxx" "${flags[@]}" -municode -mwindows finalize/reopen.cpp -o build/reopen.exe -lole32 -luuid -lwinmm -lavrt -ladvapi32
"$cxx" "${flags[@]}" finalize/gui.cpp -o build/gui.exe -lgdi32 -lole32 -luuid -lwinmm -lavrt
g++ -O3 -std=c++20 -Isrc finalize/replay.cpp -o build/replay
build/replay > finalize/replay.csv
"${PYTHON:-python3}" finalize/measure.py
"${PYTHON:-python3}" finalize/quality.py > finalize/filter.log
"${PYTHON:-python3}" finalize/details.py
