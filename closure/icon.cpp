#include <windows.h>
#include <shellapi.h>
#include <cstdio>
DWORD pid;
int found = 0;
BOOL CALLBACK inspect(HWND h, LPARAM) {
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if (p != pid)
        return TRUE;
    wchar_t cls[128]{};
    GetClassNameW(h, cls, 128);
    char label[512]{};
    WideCharToMultiByte(CP_UTF8, 0, cls, -1, label, 512, nullptr, nullptr);
    printf("class=%s visible=%d", label, IsWindowVisible(h));
    NOTIFYICONIDENTIFIER id{};
    id.cbSize = sizeof(id);
    id.hWnd = h;
    for (unsigned i = 0; i <= 1024; i++) {
        id.uID = i;
        RECT r{};
        if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &r))) {
            printf(" icon=%u", i);
            ++found;
        }
    }
    puts("");
    return TRUE;
}
int main(int argc, char **argv) {
    pid = atoi(argv[1]);
    if (argc == 3) {
        auto d = OpenDesktopA(argv[2], 0, FALSE, DESKTOP_READOBJECTS | DESKTOP_ENUMERATE);
        if (!d) {
            printf("desktop unavailable %lu\n", GetLastError());
            return 1;
        }
        EnumDesktopWindows(d, inspect, 0);
        CloseDesktop(d);
    } else
        EnumWindows(inspect, 0);
    printf("icons_found=%d\n", found);
}
