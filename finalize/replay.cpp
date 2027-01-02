#include "sync.hpp"
#include <cstdio>
#include <vector>
#include <random>
#include <fstream>

struct replay {
    std::vector<double> arrivals, wakes;
    void from_data(const char *input, const char *output) {
        std::ifstream f(input, std::ios::binary), g(output, std::ios::binary);
        double a[15], b[25];
        while (f.read((char *)a, sizeof a))
            arrivals.push_back(a[0]);
        while (g.read((char *)b, sizeof b))
            wakes.push_back(b[0]);
    }
    void run(double drift, double start, double advance, double spike, int duration) const {
        constexpr double h = 64 / 44.1, packet = 32 / 44.1;
        double dt = 1. + drift * 1e-6;
        double t = 0, last = 0, min_q = 1e6, max_q = 0, sum_q = 0, maxwait = 0, energy = 0, step = 0,
               peak = 0, err = 0;
        int in = 0, under = 0, n = 0;
        double remain = 0, ppm = 0;
        auto arrival = [&]() {
            auto j = in % arrivals.size();
            double base = (in - j) * packet;
            double burst = (in % 2200 < 5 && in > 0) ? spike : 0;
            return (base + arrivals[j] - arrivals[0] + burst) / dt;
        };
        clock_sync c;
        bool active = false;
        for (int k = 0; k < duration * 100; k++) {
            int j = k % wakes.size();
            t = start + (k - j) * 10. + wakes[j] - wakes[0];
            c.output.add(k * 10., t + 20);
            auto drain = [&](double at) {
                while (arrival() <= at) {
                    double a = arrival();
                    in++;
                    c.arrive(in * packet, a);
                    remain += packet;
                }
            };
            drain(t);
            auto want = [&] { return 10 + h + 2.6 - advance + c.edge - t; };
            double need = 10 * (1 + ppm * 1e-6) + h;
            double done = t;
            while (c.edge && (active ? remain < need : want() < 10 + h) && arrival() < t + 7.8) {
                done = arrival();
                drain(done);
            }
            if (c.warm < 32)
                continue;
            if (!active) {
                if (!c.edge || remain < std::max(want(), 10 + h))
                    continue;
                remain = ceil(std::max(want(), 10 + h) * 44.1) / 44.1;
                active = true;
            }
            if (remain < need - .015) {
                under++;
                break;
            }
            double next = n ? c.correct(10, remain - want()) : 0;
            remain -= 10 * (1 + ppm * 1e-6);
            energy += next * next;
            peak = std::max(peak, std::abs(next));
            step += (ppm - next) * (ppm - next);
            if (k > 1000)
                err += (next - drift) * (next - drift);
            ppm = next;
            n++;
            min_q = std::min(min_q, remain);
            max_q = std::max(max_q, remain);
            sum_q += remain;
            maxwait = std::max(maxwait, done - t);
            last = done;
        }
        printf("%.1f,%.2f,%.1f,%.1f,%.3f,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f\n", drift, start, advance,
               spike, last / 1000, under, min_q, sum_q / n, max_q, maxwait, sqrt(energy / n), peak,
               sqrt(step / n), sqrt(err / std::max(1, n - 1000)));
    }
};
int main() {
    replay r;
    r.from_data("finalize/data/t511-32/cb.bin", "asio/data/steady/out.bin");
    if (r.arrivals.empty() || r.wakes.empty())
        return 1;
    // Remove estimated host clock rate before looping each recording.
    for (auto &a : r.arrivals)
        a *= .999976;
    for (auto &t : r.wakes)
        t *= .999976;
    puts("ppm,phase,advance,spike,last_seconds,under,min_q,mean_q,max_q,max_wait,ppm_rms,peak,step,rmse_"
         "after10");
    for (double ahead : {0., 3., 4., 5., 6.})
        for (double phase : {.25, .75, 1.25, 1.75, 2.25, 2.75})
            for (double spike : {0., 1.5, 3.})
                r.run(0, phase, ahead, spike, 80);
    for (double d : {-250., -100., -10., -1., 0., 1., 10., 100., 250.})
        r.run(d, .75, 4., 0, 1200);
}
