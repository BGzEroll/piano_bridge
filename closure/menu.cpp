#include <windows.h>
#include <cstdio>
int main(int argc, char **argv) {
    HWND h = FindWindowW(L"PianoBridge.Gui", nullptr);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!h || argc < 2 || pid != strtoul(argv[1], nullptr, 10))
        return 1;
    printf("visible=%d\n", IsWindowVisible(h));
    SetForegroundWindow(h);
    PostMessageW(h, WM_APP + 1, 0, WM_RBUTTONUP);
    Sleep(250);
}
