#!/bin/bash
set -euo pipefail
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
cd "$(dirname "$0")/.."
if ! git cat-file -e 3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5^{commit} 2>/dev/null; then
 git fetch origin experiment/fp40
fi
mkdir -p build/ref
git archive 3ab55a675ebffbb5c7df6d5125c9b7d90adaaef5 fp40 |tar --exclude='fp40/data' -xf - -C build/ref
git archive dfee907 src tools/windows.cmake CMakeLists.txt tests |tar -xf - -C build/ref
cmake -S build/ref -B build/asio-ref -G Ninja -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/asio-ref
(
cd build/ref
bash fp40/current.sh
bash fp40/build.sh notes render
sed -i 's/for name,file in .*/for name,file in [("real_pair","current.hpp")]:/' fp40/piano.py
sed -i 's/for name,file in .*/for name,file in [("probe_pair","current.hpp")]:/' fp40/loop.py
sed -i 's/real_main real_pair/real_pair/;s/probe_main probe_pair/probe_pair/' fp40/{piano,loop}.sh
bash fp40/piano.sh
bash fp40/loop.sh
test -s build/probe_pair.exe && test -s build/real_pair.exe
)
python3 asio/combo.py
bash asio/build.sh probe reader hybrid sessions
sha256sum build/asio-ref/PianoBridge.exe build/hybrid.exe
