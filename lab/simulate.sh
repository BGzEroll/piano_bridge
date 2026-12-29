#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p lab/derived build-lab
g++ -O3 -std=c++20 -I src lab/sim.cpp -o build-lab/sim
out=lab/derived/simulation.csv
echo 'trace,mode,in,out,packet,period,drift,sec,blocks,under,over,muted,min,avg,max,sd,delay,ppm_rmse,step_avg,step_max,audio_jump,first,last,recovery_ms,changes' > "$out"
build-lab/sim "$1" >>"$out"

