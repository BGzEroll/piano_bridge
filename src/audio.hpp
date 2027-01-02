#pragma once
#include "capture.hpp"
#include "audio_path.hpp"
#include "timing.hpp"

struct stream {
    event ready;
    format fmt;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioClock> clock;
    UINT32 size{}, period{};
    UINT64 frequency{};
    REFERENCE_TIME latency{};
    bool exclusive = false;
    double playout(uint64_t written) const {
        UINT64 pos, stamp;
        if (clock->GetPosition(&pos, &stamp) != S_OK || !stamp)
            return 0;
        return stamp * .0001 + ms(written) - double(pos) * 1000 / frequency;
    }
    unsigned rate() const { return fmt.w->nSamplesPerSec; }
    double ms(double n) const { return 1000 * n / rate(); }
    void open_output(const wstring &id) {
        client = activate(id);
        check(client->GetMixFormat(&fmt.w));
        auto w = fmt.w;
        if (w->nChannels < 2)
            throw HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        if (!((fmt.tag() == WAVE_FORMAT_IEEE_FLOAT && w->wBitsPerSample == 32) ||
              (fmt.tag() == WAVE_FORMAT_PCM &&
               (w->wBitsPerSample == 16 || w->wBitsPerSample == 24 || w->wBitsPerSample == 32))))
            throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
        ComPtr<IAudioClient3> v;
        check(client.As(&v));
        UINT32 def, step, hi;
        check(v->GetSharedModeEnginePeriod(w, &def, &step, &period, &hi));
        check(v->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, period, w, nullptr));
        check(client->SetEventHandle(ready.h));
        check(client->GetBufferSize(&size));
        format current;
        check(v->GetCurrentSharedModeEnginePeriod(&current.w, &period));
        check(client->GetStreamLatency(&latency));
        check(client->GetService(IID_PPV_ARGS(&clock)));
        check(clock->GetFrequency(&frequency));
    }
    void open_input(const endpoint &d, HANDLE stop, wstring &description) {
        auto probe = activate(d.id);
        format mix;
        check(probe->GetMixFormat(&mix.w));
        REFERENCE_TIME normal{}, minimum{};
        check(probe->GetDevicePeriod(&normal, &minimum));
        HRESULT failure = AUDCLNT_E_UNSUPPORTED_FORMAT;
        supported_formats(probe.Get(), d.id, mix.w->nSamplesPerSec, [&](auto &f) {
            if (WaitForSingleObject(stop, 0) == WAIT_OBJECT_0)
                throw HRESULT_FROM_WIN32(ERROR_CANCELLED);
            const bool piano = d.name.find(L"Roland Digital Piano") != wstring::npos &&
                               f.Format.nSamplesPerSec == 44100 && normal == 100000;
            HRESULT hr =
                open_exclusive(client, [&] { return activate(d.id); }, f.Format, piano ? normal : minimum);
            if (FAILED(hr)) {
                if (!format_error(hr) && !period_error(hr))
                    check(hr);
                failure = hr;
                client.Reset();
                return false;
            }
            fmt.w = static_cast<WAVEFORMATEX *>(CoTaskMemAlloc(sizeof f));
            if (!fmt.w)
                throw HRESULT(E_OUTOFMEMORY);
            memcpy(fmt.w, &f, sizeof f);
            return true;
        });
        if (!client)
            throw failure;
        exclusive = true;
        auto trial = [&]() {
            check(client->SetEventHandle(ready.h));
            check(client->GetBufferSize(&size));
            period = size;
            description = describe();
            return validate(stop, normal);
        };
        if (!trial()) {
            if (normal <= minimum || ms(size) >= normal * .0001)
                throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
            check(open_exclusive(client, [&] { return activate(d.id); }, *fmt.w, normal));
            ResetEvent(ready.h);
            if (!trial())
                throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        }
        check(client->GetStreamLatency(&latency));
    }
    bool validate(HANDLE stop, REFERENCE_TIME normal) {
        ComPtr<IAudioCaptureClient> reader;
        check(client->GetService(IID_PPV_ARGS(&reader)));
        const double expected = ms(size);
        capture_trial trial;
        double start = now();
        HANDLE events[] = {stop, ready.h};
        check(client->Start());
        while (now() - start < 350) {
            auto res = WaitForMultipleObjects(2, events, FALSE, DWORD(4 * expected + 10));
            if (res == WAIT_OBJECT_0)
                throw HRESULT_FROM_WIN32(ERROR_CANCELLED);
            if (res != WAIT_OBJECT_0 + 1)
                break;
            for (;;) {
                BYTE *data;
                UINT32 frames;
                DWORD flags;
                auto hr = reader->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
                if (hr == AUDCLNT_S_BUFFER_EMPTY)
                    break;
                check(hr);
                double t = now();
                check(reader->ReleaseBuffer(frames));
                trial.observe(t, expected,
                              frames != size || (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY));
            }
            if (trial.irregular > 2)
                break;
        }
        check(client->Stop());
        if (trial.irregular > 2 && trial.batched(normal, rate()))
            return false;
        if (trial.irregular > 2 || trial.packets * expected < 300)
            throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        check(client->Reset());
        return true;
    }
    wstring describe() const {
        return fmt.label() + L"  ·  " + std::to_wstring(period) + L" fr" +
               (exclusive ? L"  Exclusive" : L"  IAudioClient3");
    }
    frame decode(const BYTE *p) const {
        int bytes = fmt.w->wBitsPerSample / 8;
        int valid = valid_bits(fmt.w);
        return {decode_pcm(p, bytes, valid), decode_pcm(p + bytes, bytes, valid)};
    }
    void encode(BYTE *p, frame x) const {
        auto w = fmt.w;
        if (w->nChannels > 2)
            memset(p, 0, w->nBlockAlign);
        int bytes = w->wBitsPerSample / 8;
        if (fmt.tag() == WAVE_FORMAT_IEEE_FLOAT) {
            memcpy(p, &x, sizeof x);
            return;
        }
        unsigned bits = valid_bits(w);
        double scale = double(1u << (bits - 1));
        for (int c = 0; c < 2; ++c, p += bytes) {
            float a = c ? x.r : x.l;
            int32_t sample = int32_t(std::clamp(std::nearbyint(a * scale), -scale, scale - 1));
            uint32_t q = uint32_t(sample) << (32 - bits);
            memcpy(p, reinterpret_cast<BYTE *>(&q) + 4 - bytes, bytes);
        }
    }
};

struct audio_stats {
    std::atomic<float> level[2]{};
    timing stamps;
    double skipped = 0;
    int deferred = 0, under = 0, over = 0, gap = 0, late = 0;
    int resyncs = 0;
    std::atomic<HRESULT> error{};
    std::atomic<bool> running{};
    wstring input, output, extra;
    distribution interval, work, delay, occupancy, age, padding, waits;
    double seconds = 0;
    uint64_t samples = 0;
    bool mmcss = false;
    double in_ppm = 0, out_ppm = 0, correction = 0;
    void report(FILE *f) {
        fprintf(f, "%s -> %s mmcss=%d hr=%08lx time=%.2fs\n", utf8(input).c_str(), utf8(output).c_str(),
                mmcss, error.load(), seconds);
        fprintf(f, "%s\n", utf8(extra).c_str());
        fprintf(f, "samples=%llu under=%d over=%d discontinuity=%d empty_render=%d correction=%.2fppm\n",
                (unsigned long long)samples, under, over, gap, late, correction);
        if (samples)
            fprintf(f, "input_peak_L/R=%.7f/%.7f\n", level[0].load(), level[1].load());
        fprintf(f, "capture/render_ppm=%.2f/%.2f\n", in_ppm, out_ppm);
        fprintf(f, "deferred=%d resyncs=%d\n", deferred, resyncs);
        fprintf(f, "resync_surplus_frames=%.0f\n", skipped);
        stamps.print(f);
        interval.print(f, "wake");
        work.print(f, "work");
        occupancy.print(f, "post_queue");
        age.print(f, "arrival_to_wake");
        waits.print(f, "input_wait");
        padding.print(f, "padding");
        delay.print(f, "phase_adjusted_queue");
    }
};
struct audio_config {
    endpoint in;
    wstring out;
    bool diagnostic = false;
    HWND notify = nullptr;
    ui_wake *wake = nullptr;
};

class audio_engine {
    event stop;
    std::thread thread;

  public:
    audio_stats stats;
    explicit audio_engine(audio_config cfg) {
        thread = std::thread([this, cfg] {
            try {
                apartment com;
                process(cfg);
            } catch (HRESULT hr) {
                if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
                    return;
                stats.error = hr;
                if (cfg.notify)
                    PostMessage(cfg.notify, WM_APP + 3, 0, 0);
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
        if (cfg.in.playback || cfg.in.id == cfg.out)
            throw HRESULT(E_INVALIDARG);
        stream in, out;
        ComPtr<IAudioCaptureClient> capture;
        ComPtr<IAudioRenderClient> render;
        in.open_input(cfg.in, stop.h, stats.input);
        out.open_output(cfg.out);
        check(in.client->GetService(IID_PPV_ARGS(&capture)));
        check(out.client->GetService(IID_PPV_ARGS(&render)));
        stats.output = out.describe();
        auto details = [](stream &s) {
            return L" buf=" + std::to_wstring(s.size) + L" latency_us=" + std::to_wstring(s.latency / 10) +
                   (s.frequency ? L" clock=" + std::to_wstring(s.frequency) : L"");
        };
        stats.extra = details(in) + L" ->" + details(out);
        // Leave margin before the next shared-engine quantum. If the ring is
        // short, wait only for the missing input event or the high resolution deadline.
        struct deadline_timer {
            HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                              TIMER_ALL_ACCESS);
            ~deadline_timer() {
                if (h)
                    CloseHandle(h);
            }
        } timer;
        const double period = out.ms(out.period), packet = in.ms(in.period);
        if (!timer.h)
            throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        audio_path path(in.rate(), out.rate(), in.period, out.period);
        auto &ring = path.ring;
        auto &control = path.control;
        // 48 frames of FIR lookahead plus 11 frames of phase headroom.
        const double paired_frames = ring.lookahead() + 11;
        double last_wake = 0;
        uint64_t written = out.size;
        unsigned packet_size = 0;
        double faults = 0, last_fault = 0;
        auto fault = [&](double t) {
            faults = faults * std::exp((last_fault - t) / 1200.) + 1;
            last_fault = t;
            if (faults >= 3.8)
                throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        };
        auto resync = [&](double discarded) {
            stats.skipped += discarded;
            stats.stamps.packets = 0;
            stats.correction = stats.in_ppm = stats.out_ppm = 0;
            ++stats.resyncs;
        };
        auto drain = [&]() {
            while (true) {
                BYTE *p;
                UINT32 n;
                DWORD flags;
                UINT64 position, stamp;
                auto hr = capture->GetBuffer(&p, &n, &flags, &position, &stamp);
                if (hr == AUDCLNT_S_BUFFER_EMPTY)
                    return;
                check(hr);
                double t = now(), qpc = stamp * .0001;
                double queued = ring.frames();
                packet_size = n;
                bool gap = path.arrive(position, n, qpc, t, flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY,
                                       flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR);
                if (gap) {
                    resync(queued);
                    ++stats.gap;
                }
                if (cfg.diagnostic)
                    stats.stamps.push(stats.samples, qpc, t);
                frame peaks{};
                ring.push(n, [&](int i) {
                    frame x = flags & AUDCLNT_BUFFERFLAGS_SILENT ? frame{}
                                                                 : in.decode(p + i * in.fmt.w->nBlockAlign);
                    peaks.l = std::max(peaks.l, fabsf(x.l));
                    peaks.r = std::max(peaks.r, fabsf(x.r));
                    return x;
                });
                for (int ch = 0; ch < 2; ch++) {
                    float v = ch ? peaks.r : peaks.l;
                    if (v > stats.level[ch].load(std::memory_order_relaxed))
                        stats.level[ch].store(v, std::memory_order_relaxed);
                }
                if (cfg.wake && std::max(peaks.l, peaks.r) > .001f)
                    cfg.wake->signal();
                stats.samples += n;
                check(capture->ReleaseBuffer(n));
                if (ring.over != stats.over) {
                    stats.over = ring.over;
                    resync(queued + n);
                    path.reset();
                    fault(t);
                } else if (gap)
                    fault(t);
            }
        };
        bool paired = in.rate() == 44100 && out.rate() == 48000 && in.period == 441 && out.period == 480 &&
                      cfg.in.name.find(L"Roland Digital Piano") != wstring::npos;
        if (paired) {
            auto list = devices();
            paired = std::any_of(list.begin(), list.end(), [&](auto &d) {
                return d.id == cfg.out && d.name.find(L"SHINE") != wstring::npos;
            });
        }
        priority pr;
        stats.mmcss = pr.task != nullptr;
        if (!paired)
            check(in.client->Start());
        BYTE *initial;
        check(render->GetBuffer(out.size, &initial));
        check(render->ReleaseBuffer(out.size, AUDCLNT_BUFFERFLAGS_SILENT));
        check(out.client->Start());
        if (paired) {
            // The first wake depends on whether the mixer was already running.
            // Project four steady edges onto one period and reject late wakes.
            // A 9.2 ms start offset placed Roland packets ~6-7 ms after
            // a render wake, leaving ~3 ms before the next consumption.
            HANDLE priming[] = {stop.h, out.ready.h};
            double edge = 0;
            for (int i = 0; i < 6; i++) {
                auto w = WaitForMultipleObjects(2, priming, FALSE, 2000);
                if (w == 0)
                    return;
                if (w != 1)
                    throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
                double t = now();
                if (i >= 2)
                    edge = edge ? std::min(t, edge + period) : t;
                UINT32 pad;
                check(out.client->GetCurrentPadding(&pad));
                if (pad < out.size) {
                    check(render->GetBuffer(out.size - pad, &initial));
                    check(render->ReleaseBuffer(out.size - pad, AUDCLNT_BUFFERFLAGS_SILENT));
                    written += out.size - pad;
                }
            }
            LARGE_INTEGER due;
            due.QuadPart = -LONGLONG(10000 * std::max(.01, edge + 9.2 - now()));
            if (!SetWaitableTimer(timer.h, &due, 0, nullptr, nullptr, FALSE))
                throw HRESULT_FROM_WIN32(GetLastError());
            if (WaitForSingleObject(timer.h, 100) != WAIT_OBJECT_0)
                throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
            check(in.client->Start());
        }
        stats.running = true;
        if (cfg.wake)
            cfg.wake->signal();
        double start = now(), last_input = start, last_output = start;
        HANDLE events[] = {stop.h, out.ready.h, in.ready.h};
        for (;;) {
            DWORD which = WaitForMultipleObjects(3, events, FALSE, 2000);
            if (which == WAIT_OBJECT_0)
                break;
            if (which >= 3)
                throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
            double t = now();
            if (!paired || which == 2)
                drain();
            if (path.arrival)
                last_input = path.arrival;
            if (t - last_input > 2000 || t - last_output > 2000)
                throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
            if (which != 1)
                continue;
            UINT32 pad;
            check(out.client->GetCurrentPadding(&pad));
            UINT32 limit = std::min(out.size, out.period);
            if (pad >= limit)
                continue;
            UINT32 n = limit - pad;
            last_output = t;

            if (last_wake) {
                if (cfg.diagnostic)
                    stats.interval.add(t - last_wake);
                if (ring.playing_now() && !pad && t - last_wake > 1.5 * period) {
                    ++stats.late;
                    resync(ring.frames());
                    path.reset();
                    fault(t);
                }
            }
            last_wake = t;
            if (path.arrival)
                control.plan(t, path.predicted, out.ms(written + n), paired);
            double at_wake = paired ? out.playout(written) : 0;
            double deadline = control.deadline;
            // Undo packetization and partial output blocks when converting
            // target phase into required queue depth (ms).
            auto prefill = [&]() {
                return control.target + in.ms(packet_size) + control.input.epoch - control.ref + out.ms(n) -
                       period;
            };
            auto need_input = [&]() {
                if (paired && !ring.playing_now())
                    return control.ref && ring.frames() < n * ring.ratio() + paired_frames;
                return control.ref &&
                       (ring.short_block(n) || (!ring.playing_now() && prefill() < out.ms(n) + control.fir));
            };
            double cpu_wait = 0;
            if (t < deadline && (ring.playing_now() || t - path.arrival < packet + period) && need_input()) {
                HANDLE pending[] = {stop.h, timer.h, in.ready.h};
                LARGE_INTEGER due;
                due.QuadPart = -LONGLONG(std::max(.01, deadline - now()) * 10000);
                check(SetWaitableTimer(timer.h, &due, 0, nullptr, nullptr, FALSE)
                          ? S_OK
                          : HRESULT_FROM_WIN32(GetLastError()));
                double start_wait = now();
                bool stopping = false;
                while (need_input()) {
                    double before_wait = now();
                    DWORD res = WaitForMultipleObjects(3, pending, FALSE, INFINITE);
                    cpu_wait += now() - before_wait;
                    if (res == 0) {
                        stopping = true;
                        break;
                    }
                    if (res == 1)
                        break;
                    if (res == 2)
                        drain();
                    else
                        throw HRESULT(E_FAIL);
                }
                if (stopping)
                    break;
                ++stats.deferred;
                if (cfg.diagnostic)
                    stats.waits.add(now() - start_wait);
            }

            BYTE *buf;
            check(render->GetBuffer(n, &buf));
            bool restart = !ring.playing_now();
            double fill_at_restart = ring.frames();
            double step = ring.ratio();
            double fill = prefill();
            double actual = ring.queued_ms() - fill + control.target;
            double command =
                restart  ? 0.
                : paired ? control.locked(actual, in.ms(ring.frames() - n * step - ring.lookahead() - 1))
                         : control.correct(actual);
            // pull rounds up to a whole input frame when priming.
            if (paired && restart)
                fill = out.ms(n) + in.ms(paired_frames - .5);
            bool ok = control.ref && ring.pull(n, fill, command, [&](int i, frame x) {
                out.encode(buf + i * out.fmt.w->nBlockAlign, x);
            });
            check(render->ReleaseBuffer(n, ok && !cfg.diagnostic ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));
            // The first submitted sample plays about two engine periods
            // after this wake. Predict the reference for the next block.
            double expected = ok ? (paired ? at_wake : out.playout(written)) : 0;
            path.predicted = expected ? expected + out.ms(n) - 2 * period : 0;
            written += n;
            if (ring.under != stats.under) {
                stats.under = ring.under;
                resync(ring.frames());
                path.reset();
                fault(t);
            }
            if (ok && cfg.diagnostic) {
                double before = ring.frames() + n * step;
                if (restart && stats.resyncs)
                    stats.skipped += std::max(0., fill_at_restart - before);
                stats.stamps.submit(stats.samples - before, in.rate(), now(), expected);
                stats.occupancy.add(ring.queued_ms());
                stats.correction = ring.ppm;
                stats.padding.add(out.ms(pad));
                stats.age.add(t - path.arrival);
                stats.delay.add(t - path.arrival + in.ms(before - packet_size) + out.ms(pad));
                stats.in_ppm = control.input_rate.ppm;
                stats.out_ppm = control.output_rate.ppm;
            }
            double cost = now() - t - cpu_wait;
            control.cost(cost);
            if (cfg.diagnostic)
                stats.work.add(cost);
        }
        stats.seconds = (now() - start) / 1000;
        out.client->Stop();
        in.client->Stop();
    }
};
