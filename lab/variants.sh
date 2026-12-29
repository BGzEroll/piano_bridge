#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
for variant in stable candidate; do
  if [ "$variant" = stable ]; then ref=v0.3.0; else ref=HEAD; fi
  root=build-lab/variants/$variant
  mkdir -p "$root"
  git archive "$ref" src CMakeLists.txt tools tests | tar -xf - -C "$root"
  cmake -S "$root" -B "$root/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake
  cmake --build "$root/build"
  cp "$root/build/PianoBridge.exe" "build-lab/$variant.exe"
  git rev-parse "$ref" >"build-lab/$variant.rev"
  sha256sum "build-lab/$variant.exe"
done
x86_64-w64-mingw32-objdump -p build-lab/candidate.exe|grep 'DLL Name'

