#include "source.hpp"
#include "audio.hpp"
#include "record.hpp"
#include "midi.hpp"
#include "combo.hpp"
using namespace asio;
struct timer {
    HANDLE h =
        CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    ~timer() { CloseHandle(h); }
    void arm(double due) {
        LARGE_INTEGER li;
        li.QuadPart = -LONGLONG(1 + std::max(0., due - now()) * 10000);
        if (!SetWaitableTimer(h, &li, 0, nullptr, nullptr, FALSE))
            throw E_FAIL;
    }
};
struct engine {
    source src;
    event go, quit;
    double shift, budget, guard, edge = 0, tcpu = 0;
    int signal, schedule, ms;
    std::atomic<HRESULT> failure{};
    int late = 0, miss = 0, over = 0;
    void run() {
        apartment com;
        stream out;
        auto id = default_out();
        bool ok = false;
        for (auto &e : devices())
            if (e.id == id && e.name.find(L"SHINE") != wstring::npos)
                ok = true;
        if (!ok)
            throw E_INVALIDARG;
        out.open_output(id);
        if (out.rate() != 48000 || out.period != 480 || out.fmt.tag() != 3 || out.fmt.w->nChannels != 2)
            throw E_INVALIDARG;
        ComPtr<IAudioRenderClient> r;
        check(out.client->GetService(IID_PPV_ARGS(&r)));
        resampler ring(44100, 48000);
        phase_control sync(src.block / 44.1, 10, 48. / 44.1);
        rec.output.reserve(ms / 5 + 500);
        rec.y.reserve((signal == 1 || signal == 4) ? ms * 100 : 0);
        priority pr;
        timer timeout;
        unsigned head = 0, written = 0;
        int epoch = 0, cal = 0;
        double prev_due = 0, low = 1e9, last = 0, prev = 0, anchor = 0;
        BYTE *buf;
        auto silence = [&](UINT32 n) {
            if (n) {
                check(r->GetBuffer(n, &buf));
                check(r->ReleaseBuffer(n, AUDCLNT_BUFFERFLAGS_SILENT));
                written += n;
            }
        };
        silence(out.size);
        check(out.client->Start());
        HANDLE wake[] = {quit.h, out.ready.h}, pending[] = {quit.h, timeout.h, src.tick.h};
        auto drain = [&]() {
            unsigned count = src.count.load(std::memory_order_acquire);
            while (head < count) {
                auto &a = src.rows[head];
                last = a[0];
                sync.arrive(a[3] / 44.1, last, last);
                if (cal >= 33)
                    ring.push(src.block, [&](int j) { return src.pcm[head * src.block + j]; });
                head++;
            }
        };
        double cpu0 = cpu(GetCurrentThread());
        while (true) {
            auto w = WaitForMultipleObjects(2, wake, FALSE, 500);
            if (w == 0)
                break;
            if (w != 1)
                throw E_FAIL;
            double t = now();
            UINT32 pad;
            check(out.client->GetCurrentPadding(&pad));
            if (epoch < 6) {
                if (epoch >= 2)
                    edge = edge ? std::min(edge + 10, t) : t;
                silence(out.size - pad);
                if (++epoch == 6)
                    go.signal();
                continue;
            }
            if (pad >= 480)
                continue;
            unsigned n = 480 - pad;
            if (!src.count || n != 480) {
                silence(n);
                continue;
            }
            double play = out.playout(written);
            if (prev && t - prev > 15)
                ++late;
            prev = t;
            sync.plan(t, play - 20, written / 48., true);
            double due = t + budget;
            drain();
            if (cal < 40) {
                // Work one wake behind to include arrivals up to the previous deadline.
                if (cal >= 3 && schedule >= 2) {
                    unsigned h = head;
                    double cutoff = prev_due;
                    while (h && src.rows[h - 1][0] > cutoff)
                        h--;
                    low = std::min(low, double(h * src.block) - 441. * (cal - 1));
                } else if (cal >= 3) {
                    unsigned h = head;
                    while (h && src.rows[h - 1][0] > due)
                        h--;
                    low = std::min(low, double(h * src.block) - 441. * cal);
                }
                prev_due = due;
                if (cal == 39)
                    anchor = low + 441. * 40;
                silence(n);
                rec.output.push_back({t,
                                      last,
                                      t,
                                      now(),
                                      play,
                                      0,
                                      0,
                                      0,
                                      double(written - n),
                                      double(head * src.block),
                                      double(n),
                                      double(pad),
                                      0,
                                      0,
                                      0,
                                      sync.ref,
                                      due,
                                      0,
                                      sync.input.epoch,
                                      sync.feed,
                                      0,
                                      0,
                                      sync.input_rate.ppm,
                                      sync.output_rate.ppm,
                                      0});
                ++cal;
                continue;
            }
            bool restart = !ring.playing_now();
            double want = restart ? double(head * src.block) - anchor + 441. + 48. + guard : 0;
            auto need = [&] {
                return restart ? double(head * src.block) < anchor - guard : ring.short_block(n);
            };
            double wait = 0;
            if (need() && now() < due) {
                timeout.arm(due);
                while (need()) {
                    double before = now();
                    auto c = WaitForMultipleObjects(3, pending, FALSE, 100);
                    wait += now() - before;
                    if (!c)
                        goto done;
                    if (c != 2)
                        break;
                    unsigned was = head;
                    drain();
                    if (restart)
                        want += double(head - was) * src.block;
                }
            }
            double before = now();
            check(r->GetBuffer(n, &buf));
            double step = ring.ratio();
            double depth = ring.frames(),
                   actual = ring.queued_ms() - src.block / 44.1 - sync.input.epoch + sync.ref;
            double next = restart || schedule == 0 || schedule == 2
                              ? 0
                              : sync.locked(actual, (depth - n * step - 49) / 44.1);
            bool good = ring.pull(n, restart ? (want - .5) / 44.1 : 0, next, [&](int j, frame x) {
                if (signal == 1 || signal == 4) {
                    rec.y.push_back(x.l);
                    rec.y.push_back(x.r);
                }
                out.encode(buf + 8 * j, x);
            });
            unsigned k = rec.output.size();
            bool mark = signal == 2 && k >= 60 && k % 15 == 0 && good;
            if (mark) {
                for (unsigned j = 0; j < 480; j++)
                    ((float *)buf)[2 * j] = ((float *)buf)[2 * j + 1] = tap::code(k, j);
                detector.marks.push_back({k, now()});
            } else if (good && signal == 1) {
                bool quiet = true;
                for (unsigned j = 0; j < 960; j++)
                    if (std::abs(((float *)buf)[j]) > .05f)
                        quiet = false;
                for (unsigned j = 0; j < 960; j++)
                    ((float *)buf)[j] *= quiet ? .125f : 0.f;
            }
            check(r->ReleaseBuffer(
                n, good && (signal == 1 || signal == 3 || mark) ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));
            double release = now();
            written += n;
            if (!good)
                miss++;
            over = ring.over;
            rec.output.push_back({t,
                                  last,
                                  before,
                                  release,
                                  play,
                                  depth,
                                  ring.frames(),
                                  ring.ppm,
                                  double(written - n),
                                  double(head * src.block),
                                  double(n),
                                  double(pad),
                                  double(good),
                                  double(restart),
                                  double(miss),
                                  sync.ref,
                                  due,
                                  0,
                                  sync.input.epoch,
                                  sync.feed,
                                  actual,
                                  release - t - wait,
                                  sync.input_rate.ppm,
                                  sync.output_rate.ppm,
                                  double(GetCurrentProcessorNumber())});
            if (!good || over)
                break;
        }
    done:
        out.client->Stop();
        tcpu = cpu(GetCurrentThread()) - cpu0;
    }
    int execute(int frames, int opt) {
        if (frames <= 0 || ms <= 0)
            throw E_INVALIDARG;
        src.prepare(frames, ms, opt | 16);
        src.notify = true;
        midi_monitor watch;
        if (signal == 1 || signal == 4) {
            auto names = midi_names();
            auto i = std::find(names.begin(), names.end(), L"Roland Digital Piano");
            if (i == names.end() || watch.open(i - names.begin()))
                throw E_FAIL;
        }
        if (signal == 1 || signal == 2) {
            detector.start();
            Sleep(150);
        }
        std::thread output([&] {
            try {
                run();
            } catch (HRESULT h) {
                failure = h;
            }
        });
        double t0 = now(), cpu0 = cpu();
        try {
            if (WaitForSingleObject(go.h, 2000) != 0)
                throw E_FAIL;
            timer delay;
            const double target = edge + shift;
            delay.arm(target - (schedule == 4 ? .55 : 0));
            WaitForSingleObject(delay.h, 100);
            if (schedule == 4)
                while (now() < target)
                    YieldProcessor();
            src.start();
            while (now() - t0 < ms && !failure)
                pump(10);
        } catch (HRESULT h) {
            failure = h;
        }
        quit.signal();
        output.join();
        src.stop();
        double elapsed = now() - t0, used = cpu() - cpu0;
        PROCESS_MEMORY_COUNTERS pm{};
        GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
        bool keep = (signal == 1 || signal == 4) && !watch.messages.load();
        if (signal == 1 || signal == 2)
            detector.finish();
        printf("elapsed=%.4f cpu_ms=%.3f render_cpu=%.3f peak_kb=%lu edge=%.5f shift=%.2f budget=%.2f "
               "guard=%.1f algo=%d signal=%d\n",
               elapsed, used, tcpu, DWORD(pm.PeakWorkingSetSize / 1024), edge, shift, budget, guard, schedule,
               signal);
        printf("hr=%08lx late=%d miss=%d over=%d external=%u blocks=%zu\n", failure.load(), late, miss, over,
               watch.messages.load(), rec.output.size());
        src.write(keep);
        save("out.bin", rec.output, rec.output.size());
        if (keep)
            save("output.f32", rec.y, rec.y.size());
        return failure || late || miss || over || src.faults || src.xruns || rec.output.size() < 50;
    }
};
int main(int argc, char **argv) {
    setbuf(stdout, nullptr);
    try {
        profile com;
        if (argc == 3) {
            input dev;
            dev.open(atoi(argv[1]), atoi(argv[2]));
            return 0;
        }
        if (argc != 9)
            return 2;
        engine a;
        a.ms = atoi(argv[3]);
        a.shift = atof(argv[4]);
        a.budget = atof(argv[5]);
        a.guard = atof(argv[6]);
        a.schedule = atoi(argv[7]);
        a.signal = atoi(argv[8]);
        return a.execute(atoi(argv[1]), atoi(argv[2]));
    } catch (HRESULT e) {
        printf("hr=%08lx\n", e);
        return 1;
    }
}
