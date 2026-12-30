#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
d=build-cycle/candidate
mkdir -p "$d"
git archive HEAD src CMakeLists.txt tests tools | tar xf - -C "$d"
cmake -S "$d" -B "$d/bin" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake
cmake --build "$d/bin" --target PianoBridge midi_shared midi_state loopback
cp "$d/bin/PianoBridge.exe" build-cycle/strict.exe
git rev-parse HEAD >build-cycle/strict.rev
sha256sum build-cycle/strict.exe
x86_64-w64-mingw32-objdump -p build-cycle/strict.exe |grep -E 'DLL Name|midiOut|midiIn'
