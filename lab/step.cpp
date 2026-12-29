#include "resampler.hpp"
#include <random>
#include <cstdio>
int main() {
    puts("ms,ppm,actual,queue_ms,phase_ms,input_ms,output_ms,under");
    for (int packet : {48, 144, 480}) {
        resampler r(48000, 48000, 1.3);
        std::mt19937 g(10);
        double next = 0, arrival = 0, last = 0;
        for (int t = 0; t < 180000; t += 10) {
            double drift = t < 30000 ? 0 : t < 90000 ? 300 : t < 150000 ? -300 : 0;
            auto u = [&]() { return std::generate_canonical<double, 32>(g); };
            double wake = t + .45 * u();
            auto need = [&]() {
                return r.short_block(480) || (!r.playing_now() && t - last + 8.5 > packet / 48. + 1.3);
            };
            while (arrival <= wake || (need() && arrival <= t + 8.9)) {
                last = arrival;
                r.push(packet, [](int) { return frame{}; });
                next += packet / (48 * (1 + drift * 1e-6));
                arrival = next + .35 * u();
            }
            if (r.pull(480, t - last + 8.5, packet / 48., [](int, frame) {}))
                printf("%d,%.5f,%.1f,%.4f,%.4f,%.0f,10,%d\n", t, r.ppm, drift, r.queued_ms(),
                       wake - last + r.queued_ms() + 10 - packet / 48., packet / 48., r.under);
        }
    }
}
