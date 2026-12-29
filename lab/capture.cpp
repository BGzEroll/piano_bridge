#include "audio.hpp"
#include <memory>
#include <map>
struct record {
    double wake, arrival, qpc;
    UINT64 pos, clock, stamp;
    UINT32 n;
    DWORD flags;
};
void test(const endpoint &d, int hz, WORD channels, int mode, int us, int seconds, FILE *events) {
    event ready;
    auto client = activate(d.id);
    WAVEFORMATEX w{1, channels, DWORD(hz), DWORD(hz * channels * 2), WORD(channels * 2), 16, 0};
    bool exclusive = mode != 0, notify = mode != 2;
    WAVEFORMATEX *f = &w;
    format mix;
    if (!exclusive) {
        check(client->GetMixFormat(&mix.w));
        f = mix.w;
    }
    auto period = us * 10LL;
    auto hr = client->Initialize(exclusive ? AUDCLNT_SHAREMODE_EXCLUSIVE : AUDCLNT_SHAREMODE_SHARED,
                                 notify ? AUDCLNT_STREAMFLAGS_EVENTCALLBACK : 0, period,
                                 exclusive && notify ? period : 0, f, nullptr);
    UINT32 size{};
    client->GetBufferSize(&size);
    printf("test mode=%d hz=%lu ch=%u us=%d hr=%08lx buf=%u", mode, f->nSamplesPerSec, f->nChannels, us, hr,
           size);
    if (FAILED(hr)) {
        puts("");
        return;
    }
    if (notify)
        check(client->SetEventHandle(ready.h));
    HANDLE timer = nullptr;
    if (!notify)
        timer =
            CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    ComPtr<IAudioCaptureClient> capture;
    check(client->GetService(IID_PPV_ARGS(&capture)));
    ComPtr<IAudioClock> clock;
    client->GetService(IID_PPV_ARGS(&clock));
    REFERENCE_TIME latency{};
    client->GetStreamLatency(&latency);
    vector<record> log;
    log.reserve(seconds * 4000);
    LARGE_INTEGER due;
    due.QuadPart = -std::max(5000, 5 * us);
    auto t = now();
    check(client->Start());
    int wakes = 0;
    UINT64 total = 0;
    while (now() - t < 1000 * seconds) {
        if (timer)
            SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        if (WaitForSingleObject(timer ? timer : ready.h, 1000) != 0)
            break;
        double wake = now();
        ++wakes;
        while (true) {
            BYTE *data;
            record r{};
            r.wake = wake;
            hr = capture->GetBuffer(&data, &r.n, &r.flags, &r.pos, &r.stamp);
            if (hr != S_OK || !r.n)
                break;
            r.arrival = now();
            r.qpc = r.stamp * .0001;
            total += r.n;
            check(capture->ReleaseBuffer(r.n));
            if (clock)
                clock->GetPosition(&r.clock, &r.stamp);
            log.push_back(r);
        }
        if (FAILED(hr))
            break;
    }
    client->Stop();
    double elapsed = now() - t;
    if (timer)
        CloseHandle(timer);
    printf(" latency=%.3f elapsed=%.2f wake=%d packets=%zu frames=%llu get=%08lx\n", latency * .0001, elapsed,
           wakes, log.size(), total, hr);
    for (auto &r : log)
        fprintf(events, "%d,%d,%d,%.5f,%.5f,%.4f,%llu,%llu,%llu,%u,%lu\n", mode, hz, us, r.wake, r.arrival,
                r.qpc, r.pos, r.clock, r.stamp, r.n, r.flags);
    fflush(events);
}
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    apartment com;
    auto d = devices().at(atoi(argv[1]));
    if (d.playback)
        return 2;
    auto c = activate(d.id);
    format mix;
    check(c->GetMixFormat(&mix.w));
    REFERENCE_TIME def{}, minimum{};
    check(c->GetDevicePeriod(&def, &minimum));
    printf("mix=%s default=%lld min=%lld\n", utf8(mix.label()).c_str(), def, minimum);
    int valid = 0;
    for (int hz : {32000, 44100, 48000, 88200, 96000, 192000})
        for (WORD ch : {1, 2})
            for (WORD bit : {16, 24, 32}) {
                WAVEFORMATEX f{1, ch, DWORD(hz), DWORD(hz * ch * bit / 8), WORD(ch * bit / 8), bit, 0};
                WAVEFORMATEXTENSIBLE ex{};
                ex.Format = f;
                ex.Format.wFormatTag = 0xfffe;
                ex.Format.cbSize = 22;
                ex.Samples.wValidBitsPerSample = bit;
                ex.dwChannelMask = ch == 1 ? 4 : 3;
                ex.SubFormat = {1, 0, 0x10, {128, 0, 0, 170, 0, 56, 155, 113}};
                HRESULT a = c->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &f, nullptr),
                        b = c->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &ex.Format, nullptr);
                printf("%d/%u/%u basic=%08lx ext=%08lx\n", hz, ch, bit, a, b);
                if (hz == 48000 && bit == 16 && a == 0)
                    valid = ch;
            }
    int s = atoi(argv[2]);
    if (!s)
        return 0;
    priority pr;
    auto events = fopen("capture.csv", "w");
    fprintf(events, "mode,hz,us,wake,arrival,qpc,pos,clock,stamp,n,flags\n");
    try {
        test(d, mix.w->nSamplesPerSec, mix.w->nChannels, 0, 0, s, events);
        if (valid)
            for (int hz : {48000, 44100})
                for (int mode : {1, 2})
                    for (int us : {1000, 2000, 3000, 5000, 10000}) {
                        if (mode == 2 && us != 3000 && us != 10000)
                            continue;
                        test(d, hz, valid, mode, us, s, events);
                    }
    } catch (HRESULT hr) {
        printf("failure=%08lx\n", hr);
    }
    fclose(events);
}
