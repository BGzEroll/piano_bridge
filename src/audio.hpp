#pragma once
#include "windows.hpp"
#include "resampler.hpp"
#include "phase.hpp"
#include "timing.hpp"
#include "clock_fit.hpp"

struct stream {
    event ready;
    format fmt;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioClock> clock;
    UINT32 size{}, period{};
    UINT64 frequency{};
    REFERENCE_TIME latency{};
    bool small=false,exclusive=false;
    clock_fit fit;
    void measure() {
        UINT64 pos, stamp;
        if (frequency && clock->GetPosition(&pos, &stamp) == S_OK && pos && stamp)
            fit.add(stamp * .0001, pos * 1000. / frequency);
    }
    unsigned rate() const { return fmt.w->nSamplesPerSec; }
    double ms(double n) const { return 1000 * n / rate(); }
    void open(const wstring &id, bool loop) {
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
            if (!loop) {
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
    bool try_capture(const endpoint &d, UINT rate,WORD bits,WORD valid,REFERENCE_TIME span){
        constexpr WORD channels=2;
        auto test = activate(d.id);
        WAVEFORMATEXTENSIBLE f{};
        auto &wave = f.Format;
        wave = {WAVE_FORMAT_EXTENSIBLE,    channels, rate, DWORD(channels * rate * bits / 8),
                WORD(channels * bits / 8), bits,     22};
        f.Samples.wValidBitsPerSample=valid;
        f.dwChannelMask=3;
        f.SubFormat = {WAVE_FORMAT_PCM, 0, 0x10, {128, 0, 0, 170, 0, 56, 155, 113}};
        if (test->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &wave, nullptr) != S_OK) {
            if(bits!=valid)return false;
            wave.wFormatTag = WAVE_FORMAT_PCM;
            wave.cbSize = 0;
            if (test->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &wave, nullptr) != S_OK)
                return false;
        }

        check(test->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, span, span,
                               &wave, nullptr));
        check(test->SetEventHandle(ready.h));
        UINT32 count;
        check(test->GetBufferSize(&count));
        ComPtr<IAudioCaptureClient> reader;
        check(test->GetService(IID_PPV_ARGS(&reader)));
        const double expected = count * 1000. / rate;
        unsigned packets = 0, irregular = 0;
        double start = now(), last = 0;
        check(test->Start());
        while (now() - start < 350) {
            if (WaitForSingleObject(ready.h, DWORD(4 * expected + 10)) != WAIT_OBJECT_0)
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
                if (packets > 2 &&
                    (frames != count || t - last < .45 * expected || t - last > 1.8 * expected ||
                     (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)))
                    ++irregular;
                ++packets;
                last = t;
            }
            if (irregular > 2)
                break;
        }
        check(test->Stop());
        if (irregular > 2 || packets * expected < 300) {

            throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        }
        check(test->Reset());
        check(test->GetStreamLatency(&latency));
        fmt.w = (WAVEFORMATEX *)CoTaskMemAlloc(sizeof f);
        if (!fmt.w)
            throw HRESULT(E_OUTOFMEMORY);
        memcpy(fmt.w, &f, sizeof f);
        client = test;
        period = size = count;
        exclusive = true;
        if (SUCCEEDED(client->GetService(IID_PPV_ARGS(&clock))))
            clock->GetFrequency(&frequency);
        return true;
    }
    void open_input(const endpoint& d){
        if(d.playback)throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
        auto test=activate(d.id);format mix;
        check(test->GetMixFormat(&mix.w));
        REFERENCE_TIME normal{},minimum{};
        check(test->GetDevicePeriod(&normal,&minimum));
        // Prefer the configured rate, then the common USB audio clocks.
        UINT primary=mix.w->nSamplesPerSec;
        for(UINT rate:{primary,48000u,44100u,96000u,88200u,192000u}){
            if(try_capture(d,rate,32,32,minimum)||try_capture(d,rate,32,24,minimum)||
               try_capture(d,rate,24,24,minimum)||try_capture(d,rate,16,16,minimum)) return;
        }
        throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
    }
    wstring describe() const {
        return fmt.label() + L"  ·  " + std::to_wstring(period) + L" fr" +
               (exclusive ? L"  Exclusive"
                : small   ? L"  IAudioClient3"
                          : L"  Shared");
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
    std::atomic<float> level[2]{};
    timing stamps;
    double skipped = 0;
    int deferred = 0, under = 0, over = 0, gap = 0, late = 0;
    int resyncs=0;
    std::atomic<HRESULT> error{};
    std::atomic<bool> running{};
    wstring input, output, extra;
    distribution interval, work, delay, occupancy, age, padding, waits;
    double energy = 0, seconds = 0;
    uint64_t samples = 0;
    bool mmcss = false;
    double in_ppm = 0, out_ppm = 0, correction = 0;
    void report(FILE *f) {
        fprintf(f, "%s -> %s mmcss=%d hr=%08lx time=%.2fs\n", utf8(input).c_str(), utf8(output).c_str(),
                mmcss, error.load(), seconds);
        fprintf(f, "%s\n", utf8(extra).c_str());
        fprintf(
            f, "samples=%llu rms=%.7f under=%d over=%d discontinuity=%d empty_render=%d correction=%.2fppm\n",
            (unsigned long long)samples, samples ? sqrt(energy / samples) : 0, under, over, gap, late,
            correction);
        fprintf(f, "capture_fit/render_clock_ppm=%.2f/%.2f\n", in_ppm, out_ppm);
        fprintf(f,"deferred=%d resyncs=%d\n",deferred,resyncs);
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
    bool mute=false;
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
        if (cfg.in.id == cfg.out)
            throw HRESULT(E_INVALIDARG);
        stream in,out;
        ComPtr<IAudioCaptureClient> capture;
        ComPtr<IAudioRenderClient> render;
        in.open_input(cfg.in);
        out.open(cfg.out, false);
        check(in.client->GetService(IID_PPV_ARGS(&capture)));
        check(out.client->GetService(IID_PPV_ARGS(&render)));
        stats.input = in.describe();
        stats.output = out.describe();
        auto details = [](stream &s) {
            return L" buf=" + std::to_wstring(s.size) + L" latency_us=" + std::to_wstring(s.latency / 10) +
                   L" clock=" + std::to_wstring(s.frequency);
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
        if(!timer.h)throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        resampler ring(in.rate(),out.rate());
        phase_control control(packet,period,in.ms(ring.lookahead()));
        double predicted=0,last_packet=0,last_wake=0,next_clock=0;
        unsigned packet_size=0;
        bool active=false;
        double faults=0, last_fault=0;
        auto fault=[&](double t){
            faults=faults*std::exp((last_fault-t)/1200.)+1;last_fault=t;
            if(faults>=3.8)throw HRESULT(AUDCLNT_E_BUFFER_ERROR);
        };
        auto reset=[&](){
            control=phase_control(packet,period,in.ms(ring.lookahead()));
            predicted=0;in.fit={};out.fit={};++stats.resyncs;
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
                double previous_packet = last_packet;
                last_packet = now();
                packet_size = n;
                auto breaks = stats.stamps.breaks;
                stats.stamps.push(stats.samples, position, stamp, last_packet, flags);
                // A loopback source may pause its clock without changing its position.
                const bool interrupted =
                    previous_packet && last_packet - previous_packet > 4 * std::max(packet, period);
                if (breaks != stats.stamps.breaks || interrupted)
                    in.fit = {};
                if (interrupted) {
                    reset();
                    stats.skipped += ring.frames();
                    ring.new_segment();
                }
                if (stamp && !(flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR))
                    in.fit.add(stamp * .0001, in.ms(position));
                if(active&&((flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)||breaks!=stats.stamps.breaks)){
                    ++stats.gap;fault(last_packet);
                }
                control.arrive(in.ms(position),stamp&&!(flags&AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)?stamp*.0001:0,last_packet);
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
            }
        };
        priority pr;
        stats.mmcss = pr.task != nullptr;
        check(in.client->Start());
        BYTE *initial;
        check(render->GetBuffer(out.size, &initial));
        check(render->ReleaseBuffer(out.size, AUDCLNT_BUFFERFLAGS_SILENT));
        stats.stamps.written = out.size;
        check(out.client->Start());
        stats.running = true;
        if (cfg.wake)
            cfg.wake->signal();
        double start = now();
        HANDLE events[] = {stop.h, out.ready.h, in.ready.h};
        for (;;) {
            DWORD which = WaitForMultipleObjects(3, events, FALSE, 2000);
            if (which == 0)
                break;
            if (which >= 3)
                throw HRESULT(AUDCLNT_E_DEVICE_INVALIDATED);
            double t = now();
            drain();
            if (which != 1)
                continue;
            UINT32 pad;
            check(out.client->GetCurrentPadding(&pad));
            UINT32 limit = std::min(out.size, out.period);
            if (pad >= limit)
                continue;
            UINT32 n = limit - pad;

            if (last_wake) {
                stats.interval.add(t - last_wake);
                if (active && !pad && t - last_wake > 1.5 * period) {
                    ++stats.late;
                    // A missed output quantum leaves surplus input. Re-prime only after
                    // a measured deadline loss instead of bending pitch for many seconds.
                    ring.reprime();
                    reset();fault(t);
                }
            }
            last_wake = t;
            control.plan(t,predicted,out.ms(stats.stamps.written+n));
            double deadline=control.deadline;
            auto prefill=[&](){return control.target+in.ms(packet_size)+control.input.epoch-control.ref+out.ms(n)-period;};
            auto need_input=[&](){
                return ring.short_block(n)||(!ring.playing_now()&&prefill()<out.ms(n)+control.fir);
            };
            double waiting = 0, cpu_wait = 0;
            if (last_packet && t<deadline && (ring.playing_now() || t-last_packet<packet+period) &&
                need_input()) {
                HANDLE pending[] = {stop.h, timer.h, in.ready.h};
                LARGE_INTEGER due;
                due.QuadPart = -LONGLONG(std::max(.01, deadline - now()) * 10000);
                check(SetWaitableTimer(timer.h, &due, 0, nullptr, nullptr, FALSE)
                          ? S_OK
                          : HRESULT_FROM_WIN32(GetLastError()));
                double start_wait = now(), blocked = 0;
                while (need_input()) {
                    double before_wait = now();
                    DWORD res = WaitForMultipleObjects(3, pending, FALSE, INFINITE);
                    blocked += now() - before_wait;
                    if (res == 0) {
                        stats.seconds = (now() - start) / 1000;
                        return;
                    }
                    if (res == 1)
                        break;
                    if (res == 2)
                        drain();
                    else
                        throw HRESULT(E_FAIL);
                }
                waiting = now() - start_wait;
                ++stats.deferred;
                stats.waits.add(waiting);
                cpu_wait = blocked;
            }

            BYTE *buf;
            check(render->GetBuffer(n, &buf));
            bool restart = !ring.playing_now();
            double fill_at_restart = ring.frames();
            double step = ring.ratio();
            double command=restart?0.:control.correct(ring.queued_ms()-prefill()+control.target);
            bool ok=ring.pull(n,prefill(),command,[&](int i,frame x){out.encode(buf+i*out.fmt.w->nBlockAlign,x);});
            check(render->ReleaseBuffer(n, ok && !cfg.mute ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));
            if (ok && restart && active)
                stats.skipped += std::max(0., fill_at_restart - ring.frames() - n * step);
            double expected = 0;
            if (ok)
                expected = stats.stamps.submit(stats.samples - ring.frames() - n * step, in.rate(), now(),
                                               out.clock.Get(), out.frequency, out.rate());
            predicted = expected ? expected + out.ms(n) - 2 * period : 0;
            stats.stamps.written += n;
            if(ring.under!=stats.under||ring.over!=stats.over){
                fault(t);
                reset();
                stats.skipped+=ring.frames();
                ring.new_segment();
            }
            stats.under = ring.under;
            stats.over = ring.over;
            if (ok) {
                active = true;
                stats.occupancy.add(ring.queued_ms());
                stats.correction = ring.ppm;
                stats.padding.add(out.ms(pad));
                if (packet_size) {

                    stats.age.add(t - last_packet);
                    double before = ring.queued_ms() + in.ms(n * step);
                    // Software estimate: time since packet delivery plus offset of
                    // the first rendered frame in the FIFO and existing render padding.
                    double latency = (t - last_packet) + before - in.ms(packet_size) + out.ms(pad);

                    stats.delay.add(latency);
                }
            }
            if (t >= next_clock) {
                out.measure();
                next_clock = t + 250;
                stats.in_ppm = in.fit.ppm;
                stats.out_ppm = out.fit.ppm;
            }
            double cost=now()-t-cpu_wait;
            control.cost(cost);stats.work.add(cost);
        }
        stats.seconds = (now() - start) / 1000;
        out.client->Stop();
        in.client->Stop();

    }
};
