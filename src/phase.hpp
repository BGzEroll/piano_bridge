#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>

// Fit the clock residual (timestamp - nominal position) rather than
// absolute QPC. Bucket averaging removes packet-size dependent weighting.
class rate_observer {
    struct bucket {
        double x, y;
    };
    std::array<bucket, 64> points{};
    unsigned count = 0, n = 0;
    double first = 0, sx = 0, sy = 0;
    double slope(unsigned len) const {
        double x = 0, y = 0, xx = 0, xy = 0;
        double epoch = points[(count - 1) % 64].x, base = points[(count - 1) % 64].y;
        for (unsigned i = 0; i < len; i++) {
            auto b = points[(count - 1 - i) % 64];
            double a = b.x - epoch, d = b.y - base;
            x += a;
            y += d;
            xx += a * a;
            xy += a * d;
        }
        return -1e6 * (len * xy - x * y) / (len * xx - x * x);
    }

  public:
    double fast = 0, slow = 0, ppm = 0;
    void add(double x, double time) {
        if (!n)
            first = x;
        if (x - first >= 250) {
            points[count++ % 64] = {sx / n, sy / n};
            n = 0;
            sx = sy = 0;
            first = x;
            if (count >= 5) {
                fast = slope(std::min(12u, count));
                slow = slope(std::min(64u, count));
                double diff = fast - slow;
                double blend = std::clamp((std::abs(diff) - 15.) / 100., 0., 1.);
                ppm = std::clamp(slow + diff * blend, -1500., 1500.);
            }
        }
        double residual = time - x;
        if (n)
            residual = sy / n + std::clamp(residual - sy / n, -.5, .5);
        sx += x;
        sy += residual;
        n++;
    }
};

// Low-pass phase, independent of the number of packets delivered in
// one wake. A timer anomaly may expand the guard but not move the epoch.
struct phase_track {
    double epoch = 0, pos = 0, deviation = 0, tail = 0, residual = 0;
    void add(double x, double observed, double rate) {
        if (!epoch) {
            epoch = observed;
            pos = x;
            return;
        }
        auto dt = x - pos;
        pos = x;
        epoch += dt * (1. - rate * 1e-6);
        residual = observed - epoch;
        double clipped = std::clamp(residual, -.65, .65);
        epoch += clipped * dt / (450 + dt);
        deviation += (std::abs(clipped) - deviation) * dt / (1800 + dt);
        tail = std::max(tail * std::exp(-dt / 3500.), std::min(2., std::abs(residual)));
    }
};

struct phase_control {
    double packet, period, fir;
    rate_observer input_rate, output_rate;
    phase_track input, output;
    double guard = 0, deadline = 0, target = 0, reduction = 0, danger = 0;
    double work = 0, ref = 0, drift = 0, feed = 0, ratio = 0, error = 0;
    double elapsed = 0, integral = 0;
#ifdef PB_MODEL_COMPARISON
    double mode = 2, slew = 125, amount = .86;
#else
    static constexpr double mode = 2, slew = 125, amount = .86;
#endif
    phase_control(double i, double o, double h) : packet(i), period(o), fir(h) {}
    void arrive(double pos, double stamp, double time) {
        if (stamp)
            input_rate.add(pos, stamp);
        input.add(pos, time, input_rate.ppm);
    }
    void cost(double ms) { work = std::max(work * std::exp(-period / 3000), std::min(ms, .25 * period)); }
    void plan(double t, double predicted, double pos) {
        double obs = predicted > 0 && std::abs(predicted - t) < .45 * period ? predicted : t;
        output_rate.add(pos, obs);
        output.add(pos, obs, output_rate.ppm);
        ref = output.epoch;

        elapsed += period;
        double dt = period / 1000;
        double reserve = period < 4 ? 1.6 : 1.1;
        double margin = std::min(.35 * period, .28 + work + std::max(.32, output.tail * .85));
        double uncertainty = std::min(.28 * period, .22 + std::max(3 * input.deviation, .65 * input.tail));
        if (mode == 0) {
            margin = period * (1 - amount);
            reserve = 1.3;
            uncertainty = 0;
        }
        deadline = ref + period - margin;
        // Forecast using a reserve for future tail growth. Never rely on
        // the last sub-millisecond of a nominal quantum.
        double instantaneous =
            mode == 0 ? margin : std::max(margin + uncertainty, std::min(.30 * period, 1.8));
        guard = guard == 0 ? instantaneous : guard + (instantaneous - guard) * period / (2500. + period);
        drift = input_rate.ppm - output_rate.ppm;
        feed += std::clamp(drift - feed, -300., 300.) * period / (800. + period);
        // Project the lattice of arrivals at future render deadlines.
        // The most adverse point repeats after I/gcd(I,O) render blocks.
        double usable = period - guard;
        double base = period + fir + reserve - usable;
        double predict = input.epoch - ref;
        double bound = packet;
        double slope =
            std::abs(feed) + std::max(18., std::min(300., std::abs(input_rate.fast - input_rate.slow) +
                                                              std::abs(output_rate.fast - output_rate.slow)));
        danger = 1e6;
        for (int k = 0; k < 32; k++) {
            double future = k * period;
            double p = packet * (1. - feed * 1e-6);
            double lead = usable + future - predict;
            double slack = lead - p * std::floor(lead / p);
            // slack is how late this packet can get before one whole packet is lost.
            double time = slack * 1000 / slope + future / 1000;
            danger = std::min(danger, time);
            double reachable = std::max(0., time - 3) * slew * .00075;
            bound = std::min({bound, p - slack + future * slew * 1e-6, reachable});
        }
        if (mode == 1)
            bound = std::max(0., packet - std::fmod(usable - predict + packet * 100, packet));
        if (mode == 0 || mode == 3 || elapsed < 4500)
            bound = 0;
        double quiet = std::clamp((slew * .83 - std::abs(feed)) / (slew * .60), 0., 1.);
        double limit = bound * .94 * (mode == 1 ? 1. : quiet);
        reduction += std::clamp(limit - reduction, -slew * .00095 * dt, slew * .00072 * dt);
        target = base - reduction;
    }
    double correct(double actual) {
        double dt = period * .001;
        error = actual - target;
        double raw = std::clamp(error * 650., -slew, slew);
        integral = std::clamp(integral + dt * std::clamp(error, -.18, .18) * 9., -100., 100.);
        double desired = feed + std::clamp(raw + integral, -slew, slew);
        ratio += std::clamp(desired - ratio, -400., 400.) * dt / (.24 + dt);
        return ratio;
    }
};
