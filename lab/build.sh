#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
dir=build-lab
mkdir -p "$dir"
rev=$(git rev-parse HEAD)
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
for target in "$@"; do
 if [ "$target" = stable ]; then
   git archive v0.3.0 | tar -xf - -C "$dir"
   cmake -S "$dir" -B "$dir/v3" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=tools/windows.cmake >/dev/null
   cmake --build "$dir/v3" --target PianoBridge loopback
   cp "$dir/v3/PianoBridge.exe" "$dir/stable.exe"
   cp "$dir/v3/loopback.exe" "$dir/legacy.exe"
   continue
 fi
 source=$target
 if [ "$target" = split ];then python3 lab/split.py;source=bridge;fi
 if [ "$target" = visual ];then python3 lab/auto.py; python3 lab/window.py;fi
 if [ "$target" = auto ];then python3 lab/auto.py;source=bridge;fi
 if [ "$target" = bridge ];then python3 lab/instrument.py; fi
 x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -Wextra -static -s -Wl,--no-insert-timestamp -I src -I lab -I "$dir" lab/"$source".cpp -o "$dir/$target.exe" -lavrt -lole32 -luuid -lwinmm -lpsapi -lsetupapi -lksuser -lksguid -ladvapi32 -lpdh -ld3d11 -ld2d1 -ldwrite -ldwmapi -ldxgi -lgdi32
done
echo "$rev" > "$dir/commit.txt"
