#!/bin/bash
# Build the Windows test executables from the repository root on Linux.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
mkdir -p build/base
git archive 089e26a src | tar xf - -C build/base
bash fp40/build.sh capture render ks notes
bash fp40/dsp.sh
python3 fp40/trace.py build/base/src
compile() {
 x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -static -s -I "$1" -I build -I fp40 "$2" -o "build/$3.exe" -lavrt -lole32 -luuid -lwinmm -lpsapi
}
compile build/base/src fp40/bench.cpp bench
bash fp40/current.sh
python3 fp40/split.py
compile src build/two.cpp two
bash fp40/loop.sh
bash fp40/piano.sh
for t in capture render ks notes bench observed two probe_main probe_pair real_main real_pair fast base;do
 test -s "build/$t.exe"
done
