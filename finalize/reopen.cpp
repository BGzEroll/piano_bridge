#include "audio.hpp"
#include <cstdio>
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc;
    auto args = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc > 1)
        try {
            return asio::helper(argc, args);
        } catch (HRESULT hr) {
            return hr;
        }
    auto f = fopen("data/reopen.txt", "w");
    apartment com;
    audio_engine a;
    Sleep(2400);
    DWORD id = GetProcessId(a.capture_process());
    for (int i = 0; i < 4; i++) {
        a.switch_output();
        Sleep(1000);
        fprintf(f, "reopen=%d same_host=%d capture=%d render=%08lx\n", i + 1,
                GetProcessId(a.capture_process()) == id, a.stats.running.load(), a.stats.sink_error.load());
    }
    a.finish();
    a.stats.report(f);
    fclose(f);
    return a.stats.error || a.stats.sink_error || a.stats.diag->gaps;
}
