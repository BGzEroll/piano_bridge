#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p lab/data
for run in "$@";do
 dir="build-lab/raw/$run"
 test -s "$dir/run.json"
 tar -czf "lab/data/$run.tgz" -C build-lab/raw "$run"
done
(cd lab/data && sha256sum *.tgz > SHA256SUMS)
