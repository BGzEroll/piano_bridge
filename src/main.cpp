#include "ui.hpp"
#include <psapi.h>

static double cpu() {
    FILETIME a, b, k, u;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    auto value = [](FILETIME t) { return (t.dwHighDateTime * 4294967296. + t.dwLowDateTime) * 1e-4; };
    return value(k) + value(u);
}
static int cli(int n, LPWSTR *args, FILE *log) {
    wstring mode = args[1];
    if (mode == L"--probe" && n == 3) {
        probe(log);
        return 0;
    }
    if (n != 5 || _wtoi(args[3]) <= 0)
        return 2;
    int id = _wtoi(args[2]);
    DWORD duration = 1000 * _wtoi(args[3]);
    if (mode == L"--midi") {
        midi_monitor m;
        if (auto r = m.open(id)) {
            fprintf(log, "WinMM %u\n", r);
            return 1;
        }
        Sleep(duration);
        fprintf(log, "messages=%u last=%06lx timestamp=%lu errors=%u\n", m.messages.load(), m.last.load(),
                m.time.load(), m.errors.load());
        return m.errors != 0;
    }
    bool bench = mode == L"--bench";
    if (!bench && mode != L"--monitor")
        return 2;
    auto list = devices();
    auto dest = default_out();
    if (id < 0 || id >= int(list.size()) || (bench && !list[id].playback) || list[id].id == dest)
        return 2;
    double start = now(), base = cpu();
    audio_engine audio({list[id], dest, bench, !bench});
    Sleep(duration);
    audio.finish();
    audio.stats.report(log);
    PROCESS_MEMORY_COUNTERS pm{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
    fprintf(log, "cpu_one_core=%.3f%% rss_kb=%lu peak_kb=%lu\n", (cpu() - base) * 100 / (now() - start),
            DWORD(pm.WorkingSetSize / 1024), DWORD(pm.PeakWorkingSetSize / 1024));
    return audio.stats.error || !audio.stats.delay.count || (bench && !audio.stats.energy);
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int n;
    auto args = CommandLineToArgvW(GetCommandLineW(), &n);
    apartment com;
    if (n == 1) {
        LocalFree(args);
        window app;
        return app.run();
    }
    if (n != 3 && n != 5)
        return 2;
    auto log = _wfopen(args[n - 1], L"wb");
    if (!log)
        return 2;
    int result = 1;
    try {
        result = cli(n, args, log);
    } catch (HRESULT hr) {
        fprintf(log, "error=%08lx", hr);
    }
    fclose(log);
    LocalFree(args);
    return result;
}
