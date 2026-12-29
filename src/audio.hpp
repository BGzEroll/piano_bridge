#pragma once
#include "windows.hpp"
#include "resampler.hpp"
#include "stats.hpp"

struct stream {
    event ready;
    format fmt;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioClock> clock;
    UINT32 size{}, period{};
    UINT64 frequency{};
    REFERENCE_TIME latency{};
    bool small = false;
    UINT64 first_pos = 0, first_time = 0;
    double ppm = 0;
    void measure() {
        UINT64 pos, stamp;
        if (!frequency || clock->GetPosition(&pos, &stamp) != S_OK || !pos)
            return;
        if (!first_time) {
            first_time = stamp;
            first_pos = pos;
        }
        if (stamp > first_time + 10000000)
            ppm = ((pos - first_pos) * 1e7 / frequency / (stamp - first_time) - 1) * 1e6;
    }
    unsigned rate() const { return fmt.w->nSamplesPerSec; }
    double ms(double n) const { return 1000 * n / rate(); }
    void open(const wstring &id, bool loop, bool fast) {
        client = activate(id);
        check(client->GetMixFormat(&fmt.w));
        auto w = fmt.w;
        if (!((fmt.tag() == 3 && w->wBitsPerSample == 32) ||
              (fmt.tag() == 1 &&
               (w->wBitsPerSample == 16 || w->wBitsPerSample == 24 || w->wBitsPerSample == 32))))
            throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST;
        ComPtr<IAudioClient3> v;
        UINT32 def{}, step{}, lo{}, hi{};
        if (SUCCEEDED(client.As(&v)) && SUCCEEDED(v->GetSharedModeEnginePeriod(w, &def, &step, &lo, &hi))) {
            period = def;
            if (fast && !loop) {
                small = SUCCEEDED(
                    v->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, lo, w, nullptr));
                if (small)
                    period = lo;
                else {
                    v.Reset();
                    client = activate(id);
                }
            }
        }
        if (!small)
            check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                     flags | (loop ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0), 0, 0, w, nullptr));
        check(client->SetEventHandle(ready.h));
        check(client->GetBufferSize(&size));
        if (SUCCEEDED(client.As(&v))) {
            format current;
            UINT32 p = 0;
            if (SUCCEEDED(v->GetCurrentSharedModeEnginePeriod(&current.w, &p)) && p)
                period = p;
        }
        if (!period)
            period = size;
        client->GetStreamLatency(&latency);
        if (SUCCEEDED(client->GetService(IID_PPV_ARGS(&clock))))
            clock->GetFrequency(&frequency);
    }
    wstring describe() const {
        return fmt.label() + L"  ·  " + std::to_wstring(period) + L" fr" +
               (small ? L"  IAudioClient3" : L"  Shared");
    }
    float sample(const BYTE *p) const {
        if (fmt.tag() == 3) {
            float x;
            memcpy(&x, p, 4);
            return x;
        }
        int32_t x = 0;
        int n = fmt.w->wBitsPerSample / 8;
        memcpy(reinterpret_cast<BYTE *>(&x) + 4 - n, p, n);
        return x / 2147483648.f;
    }
    frame decode(const BYTE *p) const {
        float l = sample(p);
        return {l, fmt.w->nChannels == 1 ? l : sample(p + fmt.w->wBitsPerSample / 8)};
    }
    void encode(BYTE *p, frame x) const {
        auto w = fmt.w;
        if (w->nChannels > 2)
            memset(p, 0, w->nBlockAlign);
        if (w->nChannels == 1)
            x.l = (x.l + x.r) * .5f;
        int bytes = w->wBitsPerSample / 8;
        for (int c = 0; c < std::min<int>(2, w->nChannels); ++c, p += bytes) {
            float a = c ? x.r : x.l;
            if (fmt.tag() == 3)
                memcpy(p, &a, 4);
            else {
                int32_t q = int32_t(std::clamp(double(a) * 2147483648., -2147483648., 2147483647.));
                memcpy(p, reinterpret_cast<BYTE *>(&q) + 4 - bytes, bytes);
            }
        }
    }
};

struct audio_stats {
    std::atomic<double> queue{}, ppm{}, ratio{}, estimate{}, clock_diff{};
    std::atomic<int> under{}, over{}, gap{}, late{};
    std::atomic<HRESULT> error{};
    std::atomic<bool> running{};
    wstring input, output, extra;
    distribution interval, work, delay, occupancy, age, padding;
    double energy = 0, seconds = 0;
    uint64_t samples = 0;
    bool mmcss = false;
    double in_ppm = 0, out_ppm = 0;
    void report(FILE *f) {
        fprintf(f, "%s -> %s mmcss=%d hr=%08lx time=%.2fs\n", utf8(input).c_str(), utf8(output).c_str(),
                mmcss, error.load(), seconds);
        fprintf(f, "%s\n", utf8(extra).c_str());
        fprintf(
            f, "samples=%llu rms=%.7f under=%d over=%d discontinuity=%d empty_render=%d correction=%.2fppm\n",
            (unsigned long long)samples, samples ? sqrt(energy / samples) : 0, under.load(), over.load(),
            gap.load(), late.load(), ppm.load());
        fprintf(f, "audio_clock_ppm=%.2f/%.2f\n", in_ppm, out_ppm);
        interval.print(f, "wake");
        work.print(f, "work");
        occupancy.print(f, "post_queue");
        age.print(f, "packet_age");
        padding.print(f, "padding");
        delay.print(f, "capture_to_render_queue");
    }
};
struct audio_config {
    endpoint in;
    wstring out;
    bool fast = true;
    double reserve = 2;
    bool signal = false;
};

class audio_engine {
    event stop;
    std::thread thread;

  public:
    audio_stats stats;
    std::atomic<float> gain{1};
    audio_engine(audio_config cfg, float volume) : gain(volume) {
        thread = std::thread([this, cfg] {
            try {
                apartment com;
                process(cfg);
            } catch (HRESULT hr) {
                stats.error = hr;
            }
            stats.running = false;
        });
    }
    ~audio_engine() { finish(); }
    void finish() {
        stop.signal();
        if (thread.joinable())
            thread.join();
    }

  private:
    void process(const audio_config &cfg) {
        if (cfg.in.id == cfg.out)
            throw HRESULT(E_INVALIDARG);
        stream source, in, out;
        ComPtr<IAudioCaptureClient> capture;
        ComPtr<IAudioRenderClient> render, feed;
        if (cfg.signal) {
            source.open(cfg.in.id, false, cfg.fast);
            check(source.client->GetService(IID_PPV_ARGS(&feed)));
        }
        in.open(cfg.in.id, cfg.in.playback, cfg.fast);
        out.open(cfg.out, false, cfg.fast);
        check(in.client->GetService(IID_PPV_ARGS(&capture)));
        check(out.client->GetService(IID_PPV_ARGS(&render)));
        stats.input = in.describe();
        stats.output = out.describe();
        auto details = [](stream &s) {
            return L" buf=" + std::to_wstring(s.size) + L" latency_us=" + std::to_wstring(s.latency / 10) +
                   L" clock=" + std::to_wstring(s.frequency);
        };
        stats.extra = details(in) + L" ->" + details(out);
        resampler ring(in.rate(), out.rate(), cfg.reserve);
        double last_packet = 0, last_wake = 0, phase = 0, next_clock = 0;
        UINT32 packet_size = 0;
        bool active = false;
        auto generate = [&]() {
            UINT32 pad;
            check(source.client->GetCurrentPadding(&pad));
            auto n = source.size - pad;
            if (!n)
                return;
            BYTE *p;
            check(feed->GetBuffer(n, &p));
            for (UINT32 i = 0; i < n; i++) {
                float x = .01f * sin(phase);
                phase += 2 * std::numbers::pi * 997 / source.rate();
                source.encode(p + i * source.fmt.w->nBlockAlign, {x, x});
            }
            check(feed->ReleaseBuffer(n, 0));
        };
        auto drain = [&]() {
            while (true) {
                BYTE *p;
                UINT32 n;
                DWORD flags;
                auto hr = capture->GetBuffer(&p, &n, &flags, nullptr, nullptr);
                if (hr == AUDCLNT_S_BUFFER_EMPTY)
                    return;
                check(hr);
                last_packet = now();
                packet_size = n;
                if (active && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY))
                    ++stats.gap;
                ring.push(n, [&](int i) {
                    frame x = flags & AUDCLNT_BUFFERFLAGS_SILENT ? frame{}
                                                                 : in.decode(p + i * in.fmt.w->nBlockAlign);
                    if (cfg.signal)
                        stats.energy += x.l * x.l;
                    return x;
                });
                stats.samples += n;
                check(capture->ReleaseBuffer(n));
            }
        };
        priority pr;
        stats.mmcss = pr.task != nullptr;
        if (feed) {
            generate();
            check(source.client->Start());
        }
        check(in.client->Start());
        BYTE *initial;
        check(render->GetBuffer(out.size, &initial));
        check(render->ReleaseBuffer(out.size, AUDCLNT_BUFFERFLAGS_SILENT));
        check(out.client->Start());
        stats.running = true;
        double start = now();
        HANDLE events[] = {stop.h, out.ready.h, in.ready.h, source.ready.h};
        for (;;) {
            DWORD which = WaitForMultipleObjects(feed ? 4 : 3, events, FALSE, 2000);
            if (which == 0)
                break;
            if (which >= 4)
                throw HRESULT(AUDCLNT_E_DEVICE_INVALIDATED);
            if (which == 3) {
                generate();
                continue;
            }
            double t = now();
            drain();
            if (which != 1)
                continue;
            UINT32 pad;
            check(out.client->GetCurrentPadding(&pad));
            UINT32 limit = cfg.fast ? std::min(out.size, out.period) : out.size;
            if (pad >= limit)
                continue;
            UINT32 n = limit - pad;

            if (last_wake) {
                stats.interval.add(t - last_wake);
                if (active && !pad && t - last_wake > 1.5 * out.ms(out.period))
                    ++stats.late;
            }
            last_wake = t;
            BYTE *buf;
            check(render->GetBuffer(n, &buf));
            float volume = gain.load(std::memory_order_relaxed);
            double step = ring.ratio();
            bool ok = ring.pull(n, std::max(0., t - last_packet), in.ms(in.period), [&](int i, frame x) {
                out.encode(buf + i * out.fmt.w->nBlockAlign, {x.l * volume, x.r * volume});
            });
            check(render->ReleaseBuffer(n, ok ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));
            stats.under = ring.under;
            stats.over = ring.over;
            if (ok) {
                active = true;
                stats.queue = ring.queued_ms();
                stats.occupancy.add(stats.queue);
                stats.ppm = ring.ppm;
                stats.ratio = ring.ratio();
                stats.padding.add(out.ms(pad));
                if (packet_size) {

                    stats.age.add(std::max(0., t - last_packet));
                    double before = ring.queued_ms() + in.ms(n * step);
                    // Software estimate: time since packet delivery plus offset of
                    // the first rendered frame in the FIFO and existing render padding.
                    double latency =
                        std::max(0., t - last_packet) + before - in.ms(packet_size) + out.ms(pad);
                    stats.estimate = latency;
                    stats.delay.add(latency);
                }
            }
            if (t >= next_clock) {
                in.measure();
                out.measure();
                next_clock = t + 1000;
                stats.in_ppm = in.ppm;
                stats.out_ppm = out.ppm;
                stats.clock_diff = in.ppm - out.ppm;
            }
            stats.work.add(now() - t);
        }
        stats.seconds = (now() - start) / 1000;
        out.client->Stop();
        in.client->Stop();
        if (feed)
            source.client->Stop();
    }
};
