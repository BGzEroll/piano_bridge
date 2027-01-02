#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export OPENBLAS_NUM_THREADS=1
mkdir -p build/base/src
git show 089e26a:src/resampler.hpp > build/base/src/resampler.hpp
g++ -std=c++20 -O3 -Ibuild/base/src fp40/dsp.cpp -o build/base.native
g++ -std=c++20 -O3 -Isrc fp40/dsp.cpp -o build/fast.native
g++ -std=c++20 -O3 -Isrc fp40/replay.cpp -o build/replay
build/replay > fp40/replay.csv
for f in summary metrics digital clock quality signal_check;do
 "${PYTHON:-python3}" fp40/$f.py
done
