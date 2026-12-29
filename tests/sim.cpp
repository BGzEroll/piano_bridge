#include "resampler.hpp"
#include <random>
#include <cstdio>
#include <cstdlib>

void trial(int in, int out, int packet, int block, double drift, double jitter, int seconds, double reserve) {
    resampler r(in, out, reserve);
    std::mt19937 g(10);
    double last = 0, next = 0, arrival = 0, phase = 0, low = 1e6, high = 0, sum = 0, peak = 0, prev = 0;
    int n = 0;
    for (double t = 0; t < seconds; t += double(block) / out) {
        while (arrival <= t) {
            last = arrival;
            r.push(packet, [&](int) {
                float x = sin(phase);
                phase += 2 * std::numbers::pi * 997 / in;
                return frame{x, -x};
            });
            next += packet / (in * (1 + (drift + 40 * sin(t / 50)) * 1e-6));
            arrival =
                next + jitter * (std::generate_canonical<double, 32>(g) + (g() % 1000 == 0 ? 2 : 0)) * .001;
        }
        bool ok = r.pull(block, (t - last) * 1000, packet * 1000. / in, [&](int, frame y) {
            if (t > 1)
                peak = std::max(peak, fabs(y.l - prev));
            prev = y.l;
        });
        if (t > 5 && ok) {
            double q = r.queued_ms();
            low = std::min(low, q);
            high = std::max(high, q);
            sum += q;
            n++;
        }
    }
    printf("%d->%d %d/%d drift=%+.0f jitter=%.2f reserve=%.1f seconds=%d q=%.2f/%.2f/%.2f ppm=%.1f under=%d "
           "over=%d peak_step=%.3f\n",
           in, out, packet, block, drift, jitter, reserve, seconds, low, sum / n, high, r.ppm, r.under,
           r.over, peak);
    if (!n || r.under || r.over || peak > .25)
        exit(1);
}
int main(int argc, char **argv) {
    int s = argc > 1 ? atoi(argv[1]) : 180;
    for (double d : {-250., 250.}) {
        trial(48000, 48000, 480, 480, d, .35, s, 2);
        trial(44100, 48000, 128, 240, d, .25, s, 3);
        trial(96000, 44100, 192, 128, d, .12, s, 2);
        trial(48000, 48000, 144, 96, d, .15, s, 2.5);
    }
}
