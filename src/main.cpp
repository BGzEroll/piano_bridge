#include "ui.hpp"
#include <psapi.h>

static void probe(FILE *log) {
    int i = 0;
    auto dest = default_out();
    for (auto &d : devices()) {
        fprintf(log, "%d %s%s %s ", i++, d.playback ? "out" : "in", d.id == dest ? "*" : "",
                utf8(d.name).c_str());
        try {
            auto c = activate(d.id);
            format mix;
            check(c->GetMixFormat(&mix.w));
            REFERENCE_TIME minimum{};
            check(c->GetDevicePeriod(nullptr, &minimum));
            fprintf(log, "mix=%s minimum=%.3fms", utf8(mix.label()).c_str(), minimum / 1e4);
            if (d.playback) {
                ComPtr<IAudioClient3> v;
                check(c.As(&v));
                UINT32 def, step, lo, hi;
                check(v->GetSharedModeEnginePeriod(mix.w, &def, &step, &lo, &hi));
                fprintf(log, " shared_min=%u", lo);
            } else {
                bool found = false;
                supported_formats(c.Get(), d.id, mix.w->nSamplesPerSec, [&](auto &f) {
                    auto &w = f.Format;
                    fprintf(log, " stereo=%lu/%u-in-%u/%s", w.nSamplesPerSec, valid_bits(&w),
                            w.wBitsPerSample, w.wFormatTag == WAVE_FORMAT_PCM ? "pcm" : "ext");
                    found = true;
                    return false;
                });
                if (!found)
                    fprintf(log, " stereo=none");
            }
        } catch (HRESULT hr) {
            fprintf(log, " hr=%08lx", hr);
        }
        fputc('\n', log);
    }
    i = 0;
    for (auto &name : midi_names())
        fprintf(log, "MIDI in %d %s\n", i++, utf8(name).c_str());
}

static double cpu() {
    FILETIME a, b, k, u;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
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
    auto dest = default_out();
    if (id >= list.size() || list[id].playback || list[id].id == dest)
        return 2;
    double start = now(), base = cpu();
    audio_engine audio({list[id], dest, true});
    while (!audio.stats.error && now() - start < duration)
        Sleep(20);
    audio.finish();
    audio.stats.report(log);
    PROCESS_MEMORY_COUNTERS pm{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
    fprintf(log, "cpu_one_core=%.3f%% rss_kb=%lu peak_kb=%lu\n", (cpu() - base) * 100 / (now() - start),
            DWORD(pm.WorkingSetSize / 1024), DWORD(pm.PeakWorkingSetSize / 1024));
    return audio.stats.error || !audio.stats.delay.count;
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
