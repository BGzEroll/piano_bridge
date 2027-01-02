set -eu
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
python3 fp40/loop.py
for a in probe_main probe_pair;do
x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -Wall -static -s -I build -I src -I fp40 build/$a.cpp -o build/$a.exe -lavrt -lole32 -luuid -lwinmm -lpsapi &
done
wait
