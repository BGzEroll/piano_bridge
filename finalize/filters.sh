#!/bin/bash
set -eu
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
mkdir -p build/base/src
git show dfee907:src/resampler.hpp >build/base/src/resampler.hpp
for i in 96 128;do
 dir=src; if [ "$i" = 96 ]; then dir=build/base/src;fi
 x86_64-w64-mingw32-g++-posix -std=c++20 -static -O3 -s -I "$dir" finalize/filter.cpp -o build/fir$i.exe
 g++ -std=c++20 -O3 -I "$dir" finalize/filter.cpp -o build/fir$i
done
