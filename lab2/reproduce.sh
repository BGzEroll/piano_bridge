#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-cycle/raw lab2/derived
py=build-env/bin/python
"$py" lab2/archive.py unpack
g++ -std=c++20 -O3 -Isrc lab2/replay.cpp -o build-cycle/replay
build-cycle/replay build-cycle/raw/marathon >lab2/derived/replay.csv
"$py" lab2/report.py
"$py" lab2/close.py
"$py" lab2/cycle.py |tee lab2/derived/cycle.txt
"$py" lab2/spectra.py dry b1 b2 marathon
sed 's/resampler r(in, out, 0)/resampler r(in, out)/' lab/quality.cpp >build-cycle/current.cpp
g++ -std=c++20 -O3 -Isrc build-cycle/current.cpp -o build-cycle/check
echo in,out,hz,lookahead,gain,thdn,bleed,ns >lab2/derived/quality.csv
build-cycle/check >>lab2/derived/quality.csv
