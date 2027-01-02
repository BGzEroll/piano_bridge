#include <windows.h>
#include <shellapi.h>
#include <cstdio>
int main(int argc, char **) {
    if (argc == 1) {
        auto desk = CreateDesktopW(L"PB.Closure", nullptr, nullptr, 0, GENERIC_ALL, nullptr);
        if (!desk)
            return 4;
        STARTUPINFOW s{};
        s.cb = sizeof s;
        wchar_t name[] = L"PB.Closure";
        s.lpDesktop = name;
        PROCESS_INFORMATION p{};
        wchar_t cmd[] = L"desk.exe child";
        if (!CreateProcessW(L"desk.exe", cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &s,
                            &p))
            return 2;
        printf("status=%lu\n", WaitForSingleObject(p.hProcess, 4000));
        CloseHandle(p.hThread);
        CloseHandle(p.hProcess);
        CloseDesktop(desk);
        return 0;
    }
    auto w = CreateWindowW(L"STATIC", L"PB Test", 0, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr),
                           nullptr);
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof n;
    n.uID = 23;
    n.hWnd = w;
    n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    n.uCallbackMessage = WM_APP;
    n.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wcscpy(n.szTip, L"PianoBridge Test");
    auto ok = Shell_NotifyIconW(NIM_ADD, &n);
    NOTIFYICONIDENTIFIER id{};
    id.cbSize = sizeof id;
    id.uID = 23;
    id.hWnd = w;
    RECT r{};
    auto get = Shell_NotifyIconGetRect(&id, &r);
    auto del = Shell_NotifyIconW(NIM_DELETE, &n);
    auto f = fopen("data/desktop.log", "w");
    fprintf(f, "window=%d shell=%d shell_tray=%d self_add=%d get=%08lx delete=%d\n", !!w, !!GetShellWindow(),
            !!FindWindowW(L"Shell_TrayWnd", nullptr), ok, get, del);
    fclose(f);
    DestroyWindow(w);
}
