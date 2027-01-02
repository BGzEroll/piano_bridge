#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
mkdir -p build/base/src
git show 089e26a:src/resampler.hpp > build/base/src/resampler.hpp
for a in base fast;do
 if [ "$a" = base ]; then dir=build/base/src; else dir=src;fi
 x86_64-w64-mingw32-g++-posix -std=c++20 -O3 -static -s -I"$dir" fp40/dsp.cpp -o build/$a.exe
 g++ -std=c++20 -O3 -I"$dir" fp40/dsp.cpp -o build/$a.native
done
