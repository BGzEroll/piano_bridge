#include "resampler.hpp"
#include <random>
#include <cstdio>

// Equal-period horizon test. The sink is empty so only scheduling,
// phase accumulation and FIR lookahead are measured.
int main() {
    puts("mode,initial_phase,drift,sec,initial_advance,average_phase,under,muted,first_under,min_margin,peak_"
         "ppm");
    for (int mode : {0, 6, 7})
        for (int drift : {-300, -5, 5, 300})
            for (int phase = 0; phase < 10; phase++) {
                double duration = std::abs(drift) == 5 ? 3600 : 160;
                double reserve = 1.3, advance = 8.5;
                resampler ring(48000, 48000, reserve);
                double eta = phase + .5;
                if (mode && eta < (mode == 6 ? 7. : 8.6))
                    advance = 10 + eta + reserve - (mode == 6 ? 1.6 : .6);
                double init = advance, arrival = eta - 10, next = arrival, last = 0,
                       limit = mode == 0 ? 8.9 : 9;
                std::mt19937 random(321);
                unsigned muted = 0, n = 0;
                double first = -1, delays = 0, margin = 10, peak = 0, backoff = 0, last_pressure = 0;
                for (double t = 0; t < duration * 1000; t += 10) {
                    double offset = advance - backoff;
                    double wake = t + .15 + .6 * std::generate_canonical<double, 32>(random);
                    double until = wake;
                    auto need = [&]() {
                        return ring.short_block(480) ||
                               (!ring.playing_now() && t - last + offset > 10 + reserve);
                    };
                    while (arrival <= until || (arrival <= t + limit && need())) {
                        until = std::max(until, arrival);
                        last = arrival;
                        ring.push(480, [](int) { return frame{}; });
                        next += 10 / (1 + drift * 1e-6);
                        arrival = next + .05 * std::generate_canonical<double, 32>(random) +
                                  (random() % 5000 == 0 ? .3 : 0);
                    }
                    if (need())
                        until = t + limit;
                    auto before = ring.under;
                    bool ok = ring.pull(480, t - last + offset, 10, [](int, frame) {});
                    if (ok) {
                        delays += wake - last + ring.queued_ms();
                        n++;
                        peak = std::max(peak, fabs(ring.ppm));
                        margin = std::min(margin, t + 10 - until);
                    } else if (n)
                        ++muted;
                    if (before != ring.under) {
                        if (first < 0)
                            first = t / 1000;
                        advance = 8.5;
                        backoff = std::min(advance, backoff + 1);
                        last_pressure = t;
                    } else if (until - wake > 8 && t - last_pressure > 1000) {
                        backoff = std::min(advance, backoff + (mode ? 1 : .15));
                        last_pressure = t;
                    } else if (t - last_pressure > 30000)
                        backoff = std::max(0., backoff - .0002);
                }
                printf("%d,%.2f,%d,%.0f,%.2f,%.4f,%d,%u,%.2f,%.4f,%.4f\n", mode, eta, drift, duration, init,
                       delays / n, ring.under, muted, first, margin, peak);
            }
}
