#include "ui.hpp"
#include <psapi.h>

static void probe(FILE *log) {
    int i = 0;
    auto dest = default_out();
    HKEY key = nullptr;
    auto installed =
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO\\ASIO4ALL v2", 0, KEY_READ, &key) == ERROR_SUCCESS;
    if (installed)
        RegCloseKey(key);
    fprintf(log, "ASIO4ALL x64 registered=%d\n", installed);
    for (auto &d : devices()) {
        if (piano_input(d))
            fprintf(log, "%d in %s ASIO4ALL required=44100Hz_stereo_S24in32", i, utf8(d.name).c_str());
        else if (d.id == dest)
            fprintf(log, "out* %s shared", utf8(d.name).c_str());
        else {
            ++i;
            continue;
        }
        ++i;
        fputc('\n', log);
    }
    i = 0;
    for (auto &name : midi_names())
        fprintf(log, "MIDI in %d %s\n", i++, utf8(name).c_str());
}

static double cpu(HANDLE process = GetCurrentProcess()) {
    FILETIME a, b, k, u;
    GetProcessTimes(process, &a, &b, &k, &u);
    auto value = [](FILETIME t) { return (t.dwHighDateTime * 4294967296. + t.dwLowDateTime) * 1e-4; };
    return value(k) + value(u);
}
static int cli(const wstring &mode, unsigned id, DWORD duration, FILE *log) {
    if (mode == L"--probe") {
        probe(log);
        return 0;
    }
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
    auto list = devices();
    if (id >= list.size() || !piano_input(list[id]))
        return 2;
    double start = now(), base = cpu();
    audio_engine audio;
    while (!audio.stats.error && now() - start < duration)
        Sleep(20);
    audio.finish();
    audio.stats.report(log);
    PROCESS_MEMORY_COUNTERS pm{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
    if (auto h = audio.capture_process()) {
        PROCESS_MEMORY_COUNTERS child{};
        GetProcessMemoryInfo(h, &child, sizeof child);
        fprintf(log, "asio_cpu_one_core=%.3f%% asio_peak_kb=%lu\n", cpu(h) * 100 / (now() - start),
                DWORD(child.PeakWorkingSetSize / 1024));
    }
    fprintf(log, "cpu_one_core=%.3f%% rss_kb=%lu peak_kb=%lu\n", (cpu() - base) * 100 / (now() - start),
            DWORD(pm.WorkingSetSize / 1024), DWORD(pm.PeakWorkingSetSize / 1024));
    return audio.stats.error || !audio.stats.diag->blocks || audio.stats.sink_error;
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int n;
    auto args = CommandLineToArgvW(GetCommandLineW(), &n);
    if (n >= 2 && wstring(args[1]) == L"--asio-host") {
        try {
            return asio::helper(n, args);
        } catch (HRESULT hr) {
            return hr;
        }
    }
    apartment com;
    if (n == 1) {
        LocalFree(args);
        window app;
        return app.run();
    }
    wstring mode = args[1];
    unsigned id = 0, seconds = 0;
    if (n == 5 && (mode == L"--monitor" || mode == L"--midi")) {
        auto number = [](const wchar_t *s, unsigned &value) {
            wchar_t *end;
            value = wcstoul(s, &end, 10);
            return *s >= L'0' && *s <= L'9' && !*end && value != UINT_MAX;
        };
        if (!number(args[2], id) || !number(args[3], seconds) || !seconds || seconds > MAXDWORD / 1000)
            return 2;
    } else if (n != 3 || mode != L"--probe")
        return 2;
    auto log = _wfopen(args[n - 1], L"wb");
    if (!log)
        return 2;
    int result = 1;
    try {
        result = cli(mode, id, seconds * 1000, log);
    } catch (HRESULT hr) {
        fprintf(log, "error=%08lx", hr);
    }
    fclose(log);
    LocalFree(args);
    return result;
}
