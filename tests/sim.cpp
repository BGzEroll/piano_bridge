#include "resampler.hpp"
#include "phase.hpp"
#include <random>
#include <cstdio>
#include <cstdlib>

bool trial(int in, int out, int packet, int block, double drift, double jitter, int seconds) {
    resampler r(in, out);
    std::mt19937 rng(10);
    double interval = 1000. * packet / in, period = 1000. * block / out;
    phase_control c(interval, period, r.lookahead() * 1000. / in);
    auto rnd = [&]() { return std::generate_canonical<double, 32>(rng); };
    uint64_t frames = 0, played = 0;
    double next = .27, arrival = next, phase = 0, peak = 0, prev = 0, err = 0, diff = 0, maxdiff = 0;
    int n = 0;
    for (double ref = 0; ref < seconds * 1000; ref += period) {
        double t = ref + jitter * (rnd() + (rng() % 2000 == 0 ? 2 : 0));
        double actual = drift + 40 * sin(ref / 50000);
        auto drain = [&](double until) {
            while (arrival <= until) {
                c.arrive(frames * 1000. / in, 10000 + next + .01 * (rnd() - .5), 10000 + arrival);
                frames += packet;
                r.push(packet, [&](int) {
                    float x = sin(phase);
                    phase += 2 * std::numbers::pi * 997 / in;
                    return frame{x, -x};
                });
                next += interval / (1 + actual * 1e-6);
                arrival = std::max(arrival, next + jitter * (rnd() + (rng() % 1000 == 0 ? 2 : 0)));
            }
        };
        drain(t);
        c.plan(t + 10000, ref + 10000 + .01 * (rnd() - .5), ref + period);
        auto fill = [&]() { return c.target + interval + c.input.epoch - c.ref; };
        while (arrival + 10000 <= c.deadline &&
               (r.short_block(block) || (!r.playing_now() && fill() < period + c.fir)))
            drain(arrival);
        auto before = r.ppm;
        double ratio = r.ratio();
        double cmd = r.playing_now() ? c.correct(r.queued_ms() - fill() + c.target) : 0;
        double available = r.frames();
        bool started = r.playing_now();
        if (r.pull(block, fill(), cmd, [&](int, frame y) {
                if (played > uint64_t(out))
                    peak = std::max(peak, fabs(y.l - prev));
                prev = y.l;
                ++played;
                if (y.r != -y.l)
                    std::abort();
            })) {
            if (started)
                maxdiff = std::max(maxdiff, fabs(available - r.frames() - ratio * block));
            if (t > 5000) {
                ++n;
                err += pow(r.ppm - actual, 2);
                diff += pow(r.ppm - before, 2);
            }
        }
        c.cost(.04);
    }
    printf("%d,%d,%d,%d,%.1f,%d,%d,%d,%.6f,%.6f,%.6f,%.12g\n", in, out, packet, block, drift, seconds,
           r.under, r.over, peak, sqrt(err / n), sqrt(diff / n), maxdiff);
    return n && r.under == 0 && r.over == 0 && sqrt(err / n) < 25 && peak < .25 && maxdiff < 1e-7;
}
int main(int argc, char **argv) {
    int s = argc > 1 ? atoi(argv[1]) : 180;
    bool ok = true;
    puts("input,output,packet,block,drift,seconds,under,over,jump,ppm_rmse,step,conservation_error");
    for (double d : {-250., 250.}) {
        ok &= trial(48000, 48000, 480, 480, d, .35, s);
        ok &= trial(44100, 48000, 128, 240, d, .25, s);
        ok &= trial(96000, 44100, 192, 128, d, .12, s);
        ok &= trial(48000, 48000, 144, 96, d, .15, s);
        ok &= trial(48000, 48000, 48, 480, d, .2, s);
        ok &= trial(48000, 48000, 480, 96, d, .3, s);
    }
    return !ok;
}
