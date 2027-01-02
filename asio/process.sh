#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export OPENBLAS_NUM_THREADS=1
g++ -std=c++20 -O3 -Ibuild/ref/src build/ref/fp40/dsp.cpp -o build/tone
for f in cadence replay analyze compare clock quality check;do
 "${PYTHON:-python3}" asio/$f.py
done
