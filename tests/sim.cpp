#include "resampler.hpp"
#include "clock_fit.hpp"
#include <random>
#include <cstdio>
#include <cstdlib>

void trial(int in, int out, int packet, int block, double drift, double jitter, int seconds, double reserve) {
    resampler r(in, out, reserve);
    std::mt19937 g(10);
    clock_fit clock;
    const double packet_ms = 1000. * packet / in, period = 1000. * block / out;
    double offset = .55 * std::min(packet_ms, period);
    auto rnd = [&]() { return std::generate_canonical<double, 32>(g); };
    double last = 0, next = 0, arrival = 0, phase = 0, low = 1e6, high = 0, sum = 0, peak = 0, prev = 0,
           fit_err = 0, err = 0;
    int n = 0;
    uint64_t input = 0;
    for (double time = 0; time < seconds; time += double(block) / out) {
        double t = time + jitter * (rnd() + ((g() % 2000 == 0) ? 2 : 0)) * .001;
        double actual = drift + 40 * sin(t / 50);
        double until = t;
        while (arrival <= until || ((r.short_block(block) || (!r.playing_now() && (t - last) * 1000 + offset >
                                                                                      packet_ms + reserve)) &&
                                    arrival <= t + .00072 * period)) {
            until = std::max(until, arrival);
            last = arrival;
            clock.add(next * 1000 + .01 * (rnd() - .5), 1000. * input / in);
            input += packet;
            r.push(packet, [&](int) {
                float x = sin(phase);
                phase += 2 * std::numbers::pi * 997 / in;
                return frame{x, -x};
            });
            next += packet / (in * (1 + actual * 1e-6));
            arrival = next + jitter * (rnd() + (g() % 1000 == 0 ? 2 : 0)) * .001;
        }

        bool ok = r.pull(block, (t - last) * 1000 + offset, packet_ms, [&](int, frame y) {
            if (t > 1)
                peak = std::max(peak, fabs(y.l - prev));
            prev = y.l;
        });
        if (t > 35 && ok) {
            double q = r.queued_ms();
            low = std::min(low, q);
            high = std::max(high, q);
            sum += q;
            n++;
            fit_err += pow(clock.ppm - actual, 2);
            err += pow(r.ppm - actual, 2);
        }
    }
    printf("%d->%d %d/%d drift=%+.0f jitter=%.2f seconds=%d q=%.2f/%.2f/%.2f fit_rmse=%.2f pi_rmse=%.2f "
           "under=%d over=%d peak_step=%.3f\n",
           in, out, packet, block, drift, jitter, seconds, low, sum / n, high, sqrt(fit_err / n),
           sqrt(err / n), r.under, r.over, peak);
    if (!n || r.under || r.over || peak > .25)
        exit(1);
}
int main(int argc, char **argv) {
    int s = argc > 1 ? atoi(argv[1]) : 180;
    for (double d : {-250., 250.}) {
        trial(48000, 48000, 480, 480, d, .35, s, 1.5);
        trial(44100, 48000, 128, 240, d, .25, s, 1.5);
        trial(96000, 44100, 192, 128, d, .12, s, 1.5);
        trial(48000, 48000, 144, 96, d, .15, s, 1.5);
        trial(48000, 48000, 48, 480, d, .2, s, 1.5);
        trial(48000, 48000, 480, 96, d, .3, s, 1.5);
    }
}
