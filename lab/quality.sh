#!/bin/bash
set -eu
cd "$(dirname "$0")"/..
mkdir -p build-lab/quality lab/derived
out=lab/derived/quality.csv
echo 'taps,trial,in,out,hz,lookahead,gain_db,thdn_db,bleed,ns' > "$out"
for n in 64 96 128; do
 sed "s/ceil(24 \*/ceil($((n/4)) */" src/resampler.hpp > build-lab/quality/resampler.hpp
 g++ -std=c++20 -O3 -I build-lab/quality lab/quality.cpp -o build-lab/quality/test
 for i in {1..5}; do build-lab/quality/test | sed "s/^/$n,$i,/" >> "$out";done
done
