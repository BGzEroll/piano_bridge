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
    if (mode == L"--probe") {
        probe(log);
        return 0;
    }
    if(mode==L"--midi"&&n==5){
 midi_monitor m;
 if(auto r=m.open(_wtoi(args[2]))){fprintf(log,"WinMM %u\n",r);return 1;}
 Sleep(1000*_wtoi(args[3]));
 fprintf(log,"messages=%u last=%06lx timestamp=%lu errors=%u\n",m.messages.load(),m.last.load(),m.time.load(),m.errors.load());
 return m.errors!=0;
 }
    if ((mode == L"--bench" || mode == L"--monitor") && n == 8) {
        bool bench = mode == L"--bench";
        auto list = devices();
        int i = _wtoi(args[2]), j = _wtoi(args[3]);
        if (i < 0 || j < 0 || i >= int(list.size()) || j >= int(list.size()) ||
            (bench && !list[i].playback) || !list[j].playback || i == j)
            return 2;
        double start = now(), base = cpu();
        audio_config cfg{list[i], list[j].id, bool(_wtoi(args[6])), _wtof(args[5]), bench};
        if (cfg.reserve < 0 || !std::isfinite(cfg.reserve) || cfg.reserve > 1000 || _wtoi(args[4]) <= 0)
            return 2;
        audio_engine audio(cfg, bench ? 1.f : 0.f);
        Sleep(1000 * _wtoi(args[4]));
        audio.finish();
        audio.stats.report(log);
        PROCESS_MEMORY_COUNTERS pm{};
        GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
        fprintf(log, "cpu_one_core=%.3f%% rss_kb=%lu peak_kb=%lu\n", (cpu() - base) * 100 / (now() - start),
                DWORD(pm.WorkingSetSize / 1024), DWORD(pm.PeakWorkingSetSize / 1024));
        return audio.stats.error || !audio.stats.delay.count || (bench && !audio.stats.energy);
    }
    return 2;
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
    if (n < 3)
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
