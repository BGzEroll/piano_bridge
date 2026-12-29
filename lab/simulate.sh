#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p lab/derived build-lab
g++ -O3 -std=c++20 -I src lab/sim.cpp -o build-lab/sim
out=lab/derived/simulation.csv
echo 'trace,mode,in,out,packet,period,drift,sec,blocks,under,over,muted,min,avg,max,sd,delay,ppm_rmse,step_avg,step_max,audio_jump,first,last,recovery_ms,changes' > "$out"
build-lab/sim "$1" >>"$out"

cp "$out" lab/derived/replay.csv
sed -i '2,$d' lab/derived/replay.csv
build-env/bin/python lab/replay.py mx m1 m2 p1 p2 p3 ex0 ex1 ex7 pause q0 q1 q2 q3 f1 f2 f3 f4 >>lab/derived/replay.csv
head -1 "$out" >lab/derived/hour.csv
for spec in "48000 48 480" "48000 480 480" "48000 480 48" "44100 132 480" "96000 192 480";do
 (for d in -300 300;do build-lab/sim 3600 $spec $d 3;done) > "build-lab/hour-$spec" &
done
wait
cat build-lab/hour-* >> lab/derived/hour.csv
head -1 lab/derived/simulation.csv > lab/derived/gentle.csv
for spec in "48000 48 480" "48000 480 480" "48000 480 48" "44100 132 480" "96000 192 480";do
 (for d in -300 300;do build-lab/sim 3600 $spec $d 4;done) > "build-lab/gentle-$spec" &
done
wait
cat build-lab/gentle-* >> lab/derived/gentle.csv
g++ -O3 -std=c++20 -I src lab/step.cpp -o build-lab/step
build-lab/step > lab/derived/step.csv

