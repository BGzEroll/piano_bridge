#!/bin/bash
set -eu
export PATH="$HOME/.local/pb-tools/usr/bin:$PATH"
sed -e 's/KSPROPERTY_PIN_CINSTANCES/KSPROPERTY_PIN_GLOBALCINSTANCES/' -e 's/vid_0582\&pid_029c/vid_0582\&pid_029c/g' -e 's/if(path.find(L"vid_0582/if(path.find(L"vid_0124\&pid_fb01")==wstring::npos \&\& path.find(L"VID_0124\&PID_FB01")==wstring::npos \&\& path.find(L"vid_0582/' build/ref/fp40/ks.cpp >build/global.cpp
x86_64-w64-mingw32-g++-posix -std=c++20 -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -O3 -static -s -Ibuild/ref/src build/global.cpp -o build/global.exe -lsetupapi -lksuser -lksguid -lavrt -lole32 -luuid -lwinmm
