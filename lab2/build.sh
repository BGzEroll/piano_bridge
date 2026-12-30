#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
mkdir -p build-cycle/raw build-cycle/frozen
# Preserve exactly the instrumented source used for the endurance run.
git archive 32d0827 src lab2/testbuild.py lab2/window.py lab2/record.hpp lab2/endurance.cpp lab2/trial.cpp lab | tar xf - -C build-cycle/frozen
cd build-cycle/frozen
mkdir -p build-cycle
python3 lab2/testbuild.py
python3 lab2/window.py
for name in "$@";do
 x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -Wextra -static -s -Wl,--no-insert-timestamp -I src -I lab2 -I lab -I build-cycle lab2/"$name".cpp -o ../"$name".exe -lavrt -lole32 -luuid -lwinmm -lpsapi -lsetupapi -ladvapi32 -lpdh -ld3d11 -ld2d1 -ldwrite -ldwmapi -ldxgi -lgdi32
 git rev-parse 32d0827 >../"$name".rev
done
