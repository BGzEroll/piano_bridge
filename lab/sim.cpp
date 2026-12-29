#include "resampler.hpp"
#include <cstdio>
#include <random>
#include <fstream>
#include <string>
#include <array>
using namespace std;
struct config {
    int in, out, i, o, drift, mode;
    double seconds;
};
void run(config c, const char *path = nullptr) {
    double packet = 1000. * c.i / c.in, period = 1000. * c.o / c.out;
    double reserve = c.mode == 0 ? 1.5 : 1.3,
           advance = c.mode == 0 ? .55 * min(packet, period) : .85 * period;
    double window = c.mode == 0 ? .72 : .89;
    if (c.mode >= 3 && period < 4) {
        advance = .55 * min(packet, period);
        reserve = 1.5;
        window = .72;
    }
    if (c.mode == 2) {
        advance = 1.09 * period;
        reserve = .45;
        window = .95;
    }
    resampler ring(c.in, c.out, reserve);
    vector<double> inputs, outputs;
    vector<int> sizes;
    if (path) {
        ifstream file(path);
        char key;
        double t;
        int n;
        while (file >> key >> t >> n)
            if (key == 'c') {
                inputs.push_back(t);
                sizes.push_back(n);
            } else
                outputs.push_back(t);
        if (inputs.empty() || outputs.empty())
            exit(2);
    }
    mt19937 rng(812);
    auto u = [&] { return generate_canonical<double, 32>(rng); };
    double next = 0, arrival = path ? inputs[0] : 0, last = 0, phase = 0, prev = 0;
    double minq = 1e6, maxq = 0, sum = 0, sum2 = 0, err = 0, ratio_step = 0, maxstep = 0;
    double startq = 0, endq = 0, delay = 0, firstok = -1, recovered = -1, failtime = -1, peak = 0,
           backoff = 0, last_issue = 0;
    unsigned n = 0, misses = 0, si = 0, k = 0, changes = 0;
    for (double t0 = 0; path ? k < outputs.size() : t0 < c.seconds * 1000; t0 += period, ++k) {
        double t = path ? outputs[k] : t0 + min(.35, .25 * period) * (u() + (rng() % 1000 == 0 ? 1.5 : 0));
        double actual = c.drift + 60 * sin(t / 42310.);
        double ref = c.mode && !path ? t0 : t;
        double until = t, offset = advance - backoff;
        double deadline = max(t, ref + window * period);
        auto needs = [&] {
            return ring.short_block(c.o) || (!ring.playing_now() && ref - last + offset > packet + reserve);
        };
        while (arrival <= until || ((!path || si < inputs.size()) && needs() && arrival <= deadline)) {
            until = max(until, arrival);
            last = arrival;
            int count = path ? sizes[si] : c.i;
            ring.push(count, [&](int) {
                float x = sin(phase);
                phase += 2 * numbers::pi * 997 / c.in;
                return frame{x, -x};
            });
            si++;
            if (path)
                arrival = si < inputs.size() ? inputs[si] : 1e30;
            else {
                next += packet / (1 + actual * 1e-6);
                arrival = max(last, next + min(.4, .3 * packet) * (u() + (rng() % 800 == 0 ? 2.5 : 0)));
            }
        }
        double before = ring.ppm;
        bool ok = ring.pull(c.o, ref - last + offset, packet, [&](int, frame y) {
            if (t > 5000)
                peak = max(peak, fabs(y.l - prev));
            prev = y.l;
        });
        if (firstok >= 0 && !ok) {
            misses++;
            if (failtime < 0)
                failtime = t;
        }
        if (ok && firstok < 0)
            firstok = t;
        if (ok && failtime >= 0) {
            recovered = max(recovered, t - failtime);
            failtime = -1;
        }
        if (c.mode == 1 || c.mode >= 3) {
            if ((!ok && firstok >= 0) || (until - t > .80 * period && t - last_issue > 1000)) {
                last_issue = t;
                backoff = min(advance, backoff + (c.mode == 4 && ok ? .15 : min(1., .12 * period)));
                changes++;
            } else if (t - last_issue > 30000)
                backoff = max(0., backoff - .00002 * period);
        }
        if (ok && t > (path ? outputs.front() + 300 : 5000)) {
            double q = ring.queued_ms();
            if (!n)
                startq = q;
            endq = q;
            sum += q;
            sum2 += q * q;
            minq = min(q, minq);
            maxq = max(q, maxq);
            delay += t - last + q + c.o * ring.ratio() * 1000 / c.in - packet;
            err += (ring.ppm - actual) * (ring.ppm - actual);
            ratio_step += abs(ring.ppm - before);
            maxstep = max(maxstep, abs(ring.ppm - before));
            n++;
        }
    }
    printf("%s,%d,%d,%d,%.4f,%.4f,%d,%.3f,%u,%d,%d,%u,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.4f,%.4f,%.5f,%.5f,%.4f,"
           "%.2f,%u\n",
           path ? path : "generated", c.mode, c.in, c.out, packet, period, c.drift, c.seconds, n, ring.under,
           ring.over, misses, minq, sum / n, maxq, sqrt(max(0., sum2 / n - pow(sum / n, 2))), delay / n,
           path ? 0 : sqrt(err / n), ratio_step / n, maxstep, peak, startq, endq, recovered, changes);
}
int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    double s = atof(argv[1]);
    if (argc == 7) {
        run({atoi(argv[2]), 48000, atoi(argv[3]), atoi(argv[4]), atoi(argv[5]), atoi(argv[6]), s});
        return 0;
    }
    for (int mode : {0, 1, 2, 3, 4}) {
        if (argc == 2) {
            for (int d : {-300, 300}) {
                for (int i : {1, 2, 3, 5, 10})
                    for (int o : {1, 2, 3, 5, 10})
                        run({48000, 48000, i * 48, o * 48, d, mode, s});
                run({44100, 48000, 132, 480, d, mode, s});
                run({96000, 44100, 192, 441, d, mode, s});
                run({48000, 44100, 144, 128, d, mode, s});
            }
        } else
            run({atoi(argv[3]), 48000, atoi(argv[4]), 480, 0, mode, s}, argv[2]);
    }
}
