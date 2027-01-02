#include "sync.hpp"
#include "resampler.hpp"
#include <cstdio>
#include <random>

bool simulate(double drift) {
    resampler r(44100, 48000);
    clock_sync c;
    double t = 0, next = .4, ppm = 0, peak = 0, err = 0;
    unsigned pos = 0, n = 0;
    std::mt19937 rng(19);
    for (unsigned i = 0; i < 6000; ++i) {
        t = 1000 + 10 * i + double(rng() % 500) * .001;
        c.output.add(10. * i, 1000. + 10 * i);
        auto drain = [&](double until) {
            while (next + 1000 <= until) {
                double at = next + 1000;
                do {
                    r.push(32, [&](int j) {
                        float x = std::sin((pos + j) * 2 * std::numbers::pi * 997 / 44100);
                        return frame{x, -x};
                    });
                    pos += 32;
                    c.arrive(pos / 44.1, at);
                } while (pos / 44.1 < next * (1 + drift * 1e-6));
                next += 3.;
            }
        };
        drain(t);
        if (c.warm < 32)
            continue;
        auto want = [&] { return 10 + clock_sync::reserve(r.lookahead(), 10) + c.edge - t; };
        while (next + 1000 < t + 7.8 &&
               (r.short_block(480) || (!r.playing_now() && want() < 10 + r.lookahead() / 44.1)))
            drain(next + 1000);
        double before = r.frames(), step = r.ratio();
        bool active = r.playing_now();
        ppm = active ? c.correct(10, r.queued_ms() - want()) : 0;
        if (r.pull(480, want(), ppm, [](int, frame y) {
                if (y.l != -y.r)
                    std::abort();
            })) {
            if (active)
                err = std::max(err, std::abs(before - r.frames() - step * 480));
            peak = std::max(peak, std::abs(ppm));
            n++;
        }
    }
    printf("drift %.0f final %.3f peak %.2f under %d over %d error %.3g\n", drift, ppm, peak, r.under, r.over,
           err);
    return n > 5950 && !r.under && !r.over && err < 1e-7 && std::abs(ppm - drift) < 10 && (drift || !peak);
}
int main() {
    bool ok = true;
    for (auto d : {0., -250., 250.})
        ok &= simulate(d);
    return !ok;
}
