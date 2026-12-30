#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
for variant in v0.3.0 1e07f3d; do
  d=build-cycle/$variant
  mkdir -p "$d"
  git archive "$variant" src tests tools CMakeLists.txt | tar xf - -C "$d"
  if [ "$variant" = 1e07f3d ];then git archive "$variant" lab | tar xf - -C "$d";fi
  cmake -G Ninja -S "$d" -B "$d/build" -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
  cmake --build "$d/build"
done
cp build-cycle/v0.3.0/build/PianoBridge.exe build-cycle/stable.exe
cp build-cycle/1e07f3d/build/PianoBridge.exe build-cycle/prior.exe
git rev-parse v0.3.0 >build-cycle/stable.rev
git rev-parse 1e07f3d >build-cycle/prior.rev
(cd build-cycle/1e07f3d; mkdir -p build-lab; python3 lab/auto.py
 x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -static -s -Wl,--no-insert-timestamp -I src -I lab -I build-lab lab/bridge.cpp -o ../reference.exe -lavrt -lole32 -luuid -lwinmm -lpsapi)
cp build-cycle/prior.rev build-cycle/reference.rev
sha256sum build-cycle/*.exe
