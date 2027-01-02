#pragma once
#include "api.hpp"
#include "resampler.hpp"
#include <psapi.h>
namespace asio {
inline double cpu(HANDLE h = nullptr) {
    FILETIME a, b, c, d;
    if (h)
        GetThreadTimes(h, &a, &b, &c, &d);
    else
        GetProcessTimes(GetCurrentProcess(), &a, &b, &c, &d);
    auto ms = [](FILETIME f) { return (f.dwLowDateTime + 4294967296. * f.dwHighDateTime) * .0001; };
    return ms(c) + ms(d);
}
template <class T> void save(const char *name, const vector<T> &v, size_t n) {
    auto f = fopen(name, "wb");
    fwrite(v.data(), sizeof(T), n, f);
    fclose(f);
}
struct source : input {
    using row = std::array<double, 15>;
    inline static source *self;
    buffers sides[2] = {{1, 0, {}}, {1, 1, {}}};
    vector<row> rows;
    vector<frame> pcm;
    std::atomic<unsigned> count{}, faults{}, xruns{};
    event tick;
    int block = 0;
    std::atomic<unsigned> last_fault{};
    bool notify = false, created = false, running = false;
    double launch = 0, returned = 0;
    static long msg(long op, long value, void *, double *) {
        if (op == 1)
            return value == 2 || value == 3 || (value == 7 && !(self->mode & 8)) || value == 15;
        if (op == 2)
            return 2;
        if (op == 7)
            return !(self->mode & 8);
        if (op == 15) {
            self->xruns++;
            return 1;
        }
        if (op == 3 || op == 5) {
            self->last_fault = op;
            self->faults++;
        }
        return 0;
    }
    static void flip(long index, long) { self->take(index, nullptr); }
    static timeinfo *timed(timeinfo *info, long index, long) {
        self->take(index, info);
        return nullptr;
    }
    static void rate_change(double hz) {
        if (hz != 44100) {
            self->last_fault = 100;
            self->faults++;
        }
    }
    callbacks cb = {flip, rate_change, msg, timed};
    void take(int which, timeinfo *info) {
        double t = now();
        unsigned k = count.load(std::memory_order_relaxed);
        if (k >= rows.size() || unsigned(which) > 1) {
            ++faults;
            return;
        }
        auto dst = pcm.data() + size_t(k) * block;
        uint32_t bits = 0, h = 0;
        float peak = 0;
        auto get = [&](int ch, int j) {
            auto p = (const uint8_t *)sides[ch].data[which];
            // Type 18 is a signed 32-bit container, with the 24 high bits used.
            int32_t s;
            memcpy(&s, p + 4 * j, 4);
            bits |= uint32_t(s);
            h = h * 31 + uint32_t(s);
            return s / 2147483648.f;
        };
        for (int j = 0; j < block; j++) {
            dst[j] = {get(0, j), get(1, j)};
            peak = std::max({peak, fabsf(dst[j].l), fabsf(dst[j].r)});
        }
        wide pos{}, stamp{};
        auto e = d->position(&pos, &stamp);
        rows[k] = {t,
                   now(),
                   double(which),
                   double(k) * block,
                   info ? info->pos.number() : -1.,
                   info ? info->clock.number() * 1e-6 : -1.,
                   double(info ? info->flags : 0),
                   pos.number(),
                   stamp.number() * 1e-6,
                   double(e),
                   double(bits),
                   double(h),
                   peak,
                   double(GetCurrentProcessorNumber()),
                   double(GetCurrentThreadId())};
        count.store(k + 1, std::memory_order_release);
        if (notify)
            tick.signal();
    }
    void prepare(int frames, int ms, int opt = 0) {
        self = this;
        open(frames, opt);
        if (type != 18 || frames <= 0 || ms <= 0)
            throw E_INVALIDARG;
        block = frames;
        rows.resize((ms + 2200) * 48 / block + 50);
        pcm.resize(rows.size() * block);
        auto err = d->create(sides, 2, frames, &cb);
        printf("create=%ld frames=%d preferred=%ld\n", err, frames, preferred);
        if (err)
            throw E_FAIL;
        created = true;
        long in = 0, out = 0;
        double sr = 0;
        d->latency(&in, &out);
        d->rate(&sr);
        printf("latency_in=%ld latency_out=%ld sr=%.1f\n", in, out, sr);
        for (int i = 0; i < ni + no; i++) {
            channel ch{};
            ch.id = i % 2;
            ch.input = i < ni;
            d->info(&ch);
            printf("%s id=%ld active=%ld type=%ld name=%s\n", ch.input ? "in" : "out", ch.id, ch.active,
                   ch.type, ch.name);
            if (!ch.input && ch.active)
                throw E_FAIL;
        }
        if (sr != 44100 || type != 18)
            throw E_FAIL;
    }
    void start() {
        launch = now();
        long status = d->start();
        returned = now();
        if (status)
            throw E_FAIL;
        running = true;
    }
    void stop() {
        if (running) {
            d->stop();
            running = false;
        }
        if (created) {
            d->dispose();
            created = false;
        }
    }
    void write(bool signal) {
        unsigned N = count;
        printf("last_fault=%u\n", last_fault.load());
        printf("launch=%.6f returned=%.6f callbacks=%u faults=%u xruns=%u\n", launch, returned, N,
               faults.load(), xruns.load());
        save("cb.bin", rows, N);
        if (signal)
            save("input.f32", pcm, N * block);
    }
    ~source() { stop(); }
};
inline void pump(int ms) {
    double end = now() + ms;
    do {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        MsgWaitForMultipleObjectsEx(0, nullptr, DWORD(std::max(1., std::ceil(end - now()))), QS_ALLINPUT,
                                    MWMO_INPUTAVAILABLE);
    } while (now() < end);
}
} // namespace asio
