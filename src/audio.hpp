#pragma once
#include "host.hpp"
#include "output.hpp"
#include "sync.hpp"
#include "stats.hpp"
#include <memory>

struct diagnostics {
    distribution intervals, fill, work;
    uint64_t packets = 0;
    int gaps = 0, over = 0, under = 0, late = 0, restarts = 0;
    double last = 0, peak_ppm = 0, energy = 0, in_ppm = 0, out_ppm = 0;
    unsigned blocks = 0;
    wstring output;
};
struct audio_stats {
    std::atomic<float> level[2]{};
    std::atomic<HRESULT> error{}, sink_error{};
    std::atomic<bool> running{};
    std::unique_ptr<diagnostics> diag;
    void report(FILE *f) {
        auto &d = *diag;
        fprintf(f, "ASIO4ALL 44100 Hz stereo S24/32 block=%u -> %s hr=%08lx render=%08lx\n", packet_frames,
                utf8(d.output).c_str(), error.load(), sink_error.load());
        fprintf(f, "packets=%llu frames=%llu gaps=%d blocks=%u under=%d over=%d late=%d restarts=%d\n",
                d.packets, d.packets * packet_frames, d.gaps, d.blocks, d.under, d.over, d.late, d.restarts);
        fprintf(f, "level_L/R=%.7f/%.7f input/output_ppm=%.3f/%.3f correction_rms/peak=%.3f/%.3f\n",
                level[0].load(), level[1].load(), d.in_ppm, d.out_ppm,
                std::sqrt(d.energy / std::max(1u, d.blocks)), d.peak_ppm);
        d.intervals.print(f, "callback");
        d.fill.print(f, "post_queue");
        d.work.print(f, "render_work");
    }
};

struct player {
    shared_output out;
    ComPtr<IAudioRenderClient> render;
    std::unique_ptr<resampler> fifo;
    clock_sync sync;
    double period = 0, previous = 0, previous_position = 0;
    void open(const wstring &id) {
        out.open_output(id);
        period = out.ms(out.period);
        fifo = std::make_unique<resampler>(input_rate, out.rate());
        check(out.client->GetService(IID_PPV_ARGS(&render)));
        BYTE *silence;
        check(render->GetBuffer(out.period, &silence));
        check(render->ReleaseBuffer(out.period, AUDCLNT_BUFFERFLAGS_SILENT));
        check(out.client->Start());
    }
    ~player() {
        if (out.client)
            out.client->Stop();
    }
    void reset() {
        fifo->new_segment();
        sync = {};
        previous_position = 0;
    }
    void observe_output() {
        UINT64 pos, qpc;
        if (out.clock->GetPosition(&pos, &qpc) != S_OK || !qpc)
            return;
        double x = pos * 1000. / out.frequency;
        if (x < previous_position)
            sync.output = {};
        if (x != previous_position)
            sync.output.add(x, qpc * .0001);
        previous_position = x;
    }
};
class audio_engine {
    asio::connection link;
    event change;
    HWND win;
    ui_wake *wake;
    std::thread worker;
    uint64_t cursor = 0, expected = 0;
    double last_packet = 0;
    bool alignment_checked = false;
    std::unique_ptr<player> sink;
    void signal() {
        if (win)
            PostMessageW(win, WM_APP + 3, 0, 0);
    }
    void output_status(HRESULT hr) {
        stats.sink_error = hr;
        signal();
    }
    void reopen() {
        sink.reset();
        try {
            auto id = default_out();
            if (id.empty()) {
                output_status(HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
                return;
            }
            auto p = std::make_unique<player>();
            p->open(id);
            if (stats.diag)
                stats.diag->output = p->out.fmt.label() + L" " + std::to_wstring(p->out.period) + L" fr";
            sink = std::move(p);
            output_status(S_OK);
        } catch (HRESULT hr) {
            output_status(hr);
        }
    }
    void drain() {
        auto &src = *link.view.data;
        const auto end = src.published.load(std::memory_order_acquire);
        if (end == cursor)
            return;
        frame peaks{};
        auto d = stats.diag.get();
        while (cursor < end) {
            packet p;
            if (!src.read(cursor, p)) {
                if (d)
                    ++d->over;
                if (sink)
                    sink->reset();
                cursor = end;
                expected = 0;
                return;
            }
            ++cursor;
            last_packet = p.arrival;
            if (!alignment_checked) {
                uint32_t bits = 0;
                for (unsigned j = 0; j < packet_frames; j++)
                    bits |= uint32_t(p.left[j]) | uint32_t(p.right[j]);
                if (bits & 255)
                    throw asio::no_input;
                alignment_checked = bits != 0;
            }
            if (expected && expected != p.position) {
                if (cursor == 2)
                    throw asio::no_input;
                if (d)
                    ++d->gaps;
                if (sink)
                    sink->reset();
            }
            expected = p.position + packet_frames;
            if (d) {
                ++d->packets;
                if (d->last)
                    d->intervals.add(p.arrival - d->last);
                d->last = p.arrival;
            }
            auto sample = [&](int i) {
                frame v{p.left[i] / 2147483648.f, p.right[i] / 2147483648.f};
                peaks.l = std::max(peaks.l, fabsf(v.l));
                peaks.r = std::max(peaks.r, fabsf(v.r));
                return v;
            };
            if (sink) {
                sink->sync.arrive(double(expected) * 1000 / input_rate, p.arrival);
                auto &fifo = *sink->fifo;
                auto over = fifo.over;
                fifo.push(packet_frames, sample);
                if (over != fifo.over) {
                    if (d)
                        ++d->over;
                    sink->reset();
                }
            } else {
                for (unsigned i = 0; i < packet_frames; i++)
                    sample(i);
            }
        }
        for (int i = 0; i < 2; i++) {
            float v = i ? peaks.r : peaks.l;
            if (v > stats.level[i].load(std::memory_order_relaxed))
                stats.level[i].store(v, std::memory_order_relaxed);
        }
        if (!stats.running.load(std::memory_order_relaxed)) {
            stats.running = true;
            signal();
        }
        if (wake && std::max(peaks.l, peaks.r) > .001f)
            wake->signal();
    }
    void play(HANDLE timer) {
        auto &s = *sink;
        auto &fifo = *s.fifo;
        auto &sync = s.sync;
        auto d = stats.diag.get();
        const double t = now();
        UINT32 pad;
        check(s.out.client->GetCurrentPadding(&pad));
        if (pad >= s.out.period)
            return;
        if (s.previous && t - s.previous > 1.5 * s.period && fifo.playing_now()) {
            if (d)
                ++d->late;
            s.reset();
        }
        s.previous = t;
        const unsigned n = s.out.period - pad;
        const double length = s.out.ms(n);
        s.observe_output();
        drain();
        // Target the mean queue on the render wake, before waiting for
        // any missing input. The wait is local to this thread.
        double reserve = sync.reserve(fifo.lookahead(), s.period);
        auto goal = [&] { return length + reserve + sync.edge - t; };
        auto need = [&] {
            if (!sync.edge)
                return false;
            return fifo.short_block(n) ||
                   (!fifo.playing_now() && goal() < length + fifo.lookahead() * 1000. / input_rate);
        };
        double blocked = 0;
        double deadline = t + std::min(s.period * .78, s.period - .65);
        if (need() && now() < deadline) {
            LARGE_INTEGER due;
            due.QuadPart = -LONGLONG(std::max(.001, deadline - now()) * 10000);
            if (!SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
                throw HRESULT_FROM_WIN32(GetLastError());
            HANDLE ev[] = {link.stop.h, link.child.h, change.h, timer, link.ready.h};
            auto &armed = link.view.data->armed;
            while (need()) {
                armed = true;
                drain();
                if (!need())
                    break;
                double before = now();
                DWORD w = WaitForMultipleObjects(5, ev, FALSE, INFINITE);
                blocked += now() - before;
                if (w != 4) {
                    if (w == 2)
                        change.signal();
                    if (w < 3) {
                        armed = false;
                        return;
                    }
                    if (w == WAIT_FAILED)
                        throw E_FAIL;
                    break;
                }
                drain();
            }
            armed = false;
        }
        BYTE *buf;
        check(s.render->GetBuffer(n, &buf));
        double want = goal();
        double next = fifo.playing_now() ? sync.correct(length, fifo.queued_ms() - want) : 0;
        int before = fifo.under;
        bool ok = sync.warm >= 32 && fifo.pull(n, want, next, [&](int i, frame x) {
            s.out.encode(buf + i * s.out.fmt.w->nBlockAlign, x);
        });
        check(s.render->ReleaseBuffer(n, ok && !d ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));
        if (fifo.under != before) {
            if (d)
                ++d->under;
            s.reset();
        }
        if (d && ok) {
            d->blocks++;
            d->work.add(now() - t - blocked);
            d->fill.add(fifo.queued_ms());
            d->in_ppm = sync.input.ppm;
            d->out_ppm = sync.output.ppm;
            d->energy += next * next;
            d->peak_ppm = std::max(d->peak_ppm, std::abs(next));
        }
    }
    HRESULT listen() {
        auto result = link.start();
        if (result != S_OK)
            return result;
        cursor = expected = 0;
        alignment_checked = false;
        last_packet = now();
        asio::handle timer(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                                  TIMER_ALL_ACCESS));
        reopen();
        priority pr;
        for (;;) {
            HANDLE ev[] = {link.stop.h, link.child.h, change.h, sink ? sink->out.ready.h : link.ready.h};
            DWORD w = WaitForMultipleObjects(4, ev, FALSE, sink ? 2000 : 30);
            if (w == WAIT_TIMEOUT) {
                drain();
                if (sink) {
                    sink.reset();
                    output_status(AUDCLNT_E_DEVICE_INVALIDATED);
                }
                if (now() - last_packet > 1500)
                    return asio::reset_request;
                continue;
            }
            if (w == 0)
                return S_OK;
            if (w == 1) {
                auto hr = link.status();
                return SUCCEEDED(hr) && WaitForSingleObject(link.stop.h, 0) != WAIT_OBJECT_0 ? E_FAIL : hr;
            }
            if (w == 2) {
                reopen();
                continue;
            }
            if (w != 3)
                throw E_FAIL;
            if (!sink)
                continue;
            try {
                play(timer.h);
                if (now() - last_packet > 1500)
                    return asio::reset_request;
            } catch (HRESULT hr) {
                if (hr == asio::no_input)
                    throw;
                sink.reset();
                output_status(hr);
            }
        }
    }
    HRESULT session() {
        HRESULT result;
        try {
            result = listen();
        } catch (HRESULT hr) {
            result = hr;
        }
        // Release WASAPI on the worker before its COM apartment exits.
        sink.reset();
        stats.running = false;
        HRESULT cleanup = link.close();
        return FAILED(cleanup) ? cleanup : result;
    }
    void run() {
        try {
            apartment com;
            HRESULT result = session();
            if (result == asio::reset_request && WaitForSingleObject(link.stop.h, 0) != WAIT_OBJECT_0) {
                signal();
                if (stats.diag) {
                    ++stats.diag->restarts;
                    stats.diag->last = 0;
                }
                result = session();
            }
            check(result);
        } catch (HRESULT hr) {
            stats.error = hr;
        }
        finished = true;
        signal();
    }

  public:
    audio_stats stats;
    std::atomic<bool> finished{};
    void request_stop() { SetEvent(link.stop.h); }
    audio_engine(HWND notify = nullptr, ui_wake *ui = nullptr) : win(notify), wake(ui) {
        if (!win)
            stats.diag = std::make_unique<diagnostics>();
        worker = std::thread([this] { run(); });
    }
    HANDLE capture_process() const { return link.child.h; }
    void switch_output() { change.signal(); }
    void finish() {
        if (!worker.joinable())
            return;
        request_stop();
        worker.join();
    }
    ~audio_engine() { finish(); }
};
