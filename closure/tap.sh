set -eu
mkdir -p build/closure/tap
cp src/* build/closure/tap/
sed -i '1i #include "premix.hpp"' build/closure/tap/audio.hpp
sed -i '/s.out.encode/i\            tap.push(x);' build/closure/tap/audio.hpp
sed -i '/finished = true;/i\        tap.finish();' build/closure/tap/audio.hpp
x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -static -s -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -Iclosure -Ibuild/closure/tap -mwindows -municode build/closure/tap/main.cpp build/finish/CMakeFiles/PianoBridge.dir/src/app.rc.res -o build/closure/tap/PianoBridge.exe -lole32 -luuid -lwinmm -lavrt -lpsapi -ld2d1 -ldwrite -ldwmapi -ladvapi32 -ld3d11 -ldxgi -lgdi32
