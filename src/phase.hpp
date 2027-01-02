#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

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
    double epoch = 0, pos = 0, deviation = 0, tail = 0;
    void add(double x, double observed, double rate) {
        if (!epoch) {
            epoch = observed;
            pos = x;
            return;
        }
        auto dt = x - pos;
        pos = x;
        epoch += dt * (1. - rate * 1e-6);
        double residual = observed - epoch;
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
    double guard = 0, deadline = 0, target = 0, reduction = 0;
    double work = 0, ref = 0, feed = 0, ratio = 0;
    double elapsed = 0, integral = 0;
    // All times and nominal device positions are in ms. Only the deliberate
    // change in queue depth is slew-limited. Device drift is independent.
    static constexpr double slew = 75;
    static constexpr int horizon = 32;
    bool optimize;
    phase_control(double i, double o, double h) : packet(i), period(o), fir(h) {
        // Largest gap in the render phases modulo one capture packet is
        // the best possible saving over this horizon, before safety margins.
        std::array<double, horizon + 1> gaps;
        for (int k = 0; k < horizon; ++k)
            gaps[k] = std::fmod(k * period, packet);
        gaps[horizon] = packet;
        std::sort(gaps.begin(), gaps.end());
        optimize = false;
        for (int k = 1; k <= horizon; k++)
            if (gaps[k] - gaps[k - 1] > 1.0)
                optimize = true;
    }
    void arrive(double pos, double stamp, double time) {
        if (stamp)
            input_rate.add(pos, stamp);
        input.add(pos, time, input_rate.ppm);
    }
    void cost(double ms) { work = std::max(work * std::exp(-period / 3000), std::min(ms, .25 * period)); }
    void plan(double t, double predicted, double pos, bool paired = false) {
        double obs = predicted > 0 && std::abs(predicted - t) < .45 * period ? predicted : t;
        output_rate.add(pos, obs);
        output.add(pos, obs, output_rate.ppm);
        ref = output.epoch;

        elapsed += period;

        double reserve = period < 4 ? 1.6 : 1.1;
        double margin = std::min(.35 * period, .28 + work + std::max(.32, output.tail * .85));
        double uncertainty = std::min(.28 * period, .22 + std::max(3 * input.deviation, .65 * input.tail));
        deadline = ref + period - margin;
        // Forecast using a reserve for future tail growth. Never rely on
        // the last sub-millisecond of a nominal quantum.
        double instantaneous = std::max(margin + uncertainty, std::min(.30 * period, 1.8));
        guard = guard == 0 ? instantaneous : guard + (instantaneous - guard) * period / (2500. + period);
        double drift = input_rate.ppm - output_rate.ppm;
        feed += std::clamp(drift - feed, -300., 300.) * period / (800. + period);
        // Project the lattice of arrivals at future render deadlines.
        // The most adverse point repeats after I/gcd(I,O) render blocks.
        double usable = period - guard;
        target = guard + fir + reserve;
        if (paired || !optimize || elapsed < 4500)
            return;
        double predict = input.epoch - ref;
        double bound = packet;
        double slope =
            std::abs(feed) + std::max(18., std::min(300., std::abs(input_rate.fast - input_rate.slow) +
                                                              std::abs(output_rate.fast - output_rate.slow)));
        double p = packet * (1. - feed * 1e-6);
        for (int k = 0; k < horizon; k++) {
            double future = k * period;
            double lead = usable + future - predict;
            double slack = lead - p * std::floor(lead / p);
            // slack is how late this packet can get before one whole packet is lost.
            // Seconds until the clock drift can consume the slack.
            double time = slack * 1000 / slope + future / 1000;
            double reachable = std::max(0., time - 3) * slew * .00075;
            bound = std::min({bound, p - slack + future * slew * 1e-6, reachable});
        }
        double quiet = std::clamp((slew * .83 - std::abs(feed)) / (slew * .60), 0., 1.);
        double limit = bound * .94 * quiet;
        double dt = period / 1000;
        reduction += std::clamp(limit - reduction, -slew * .00095 * dt, slew * .00072 * dt);
        target -= reduction;
    }
    // Estimate relative phase in one-second windows. USB completion
    // quantization should not modulate the pitch of synchronous streams.
    double sum_phase = 0, anchor = 0, trim = 0;
    unsigned paired_blocks = 0;
    double locked(double actual, double headroom) {
        sum_phase += actual;
        if (++paired_blocks % 100 == 0) {
            double x = sum_phase / 100;
            sum_phase = 0;
            if (paired_blocks <= 300)
                anchor = x;
            double e = x - anchor;
            trim = std::abs(e) < .20 ? 0. : feed + std::clamp((e - std::copysign(.20, e)) * 150., -75., 75.);
        }
        ratio += (trim - ratio) * .01;
        // Faster capture can arrive earlier without providing another
        // complete packet. Spend no more than the spare FIFO in one second.
        ratio = std::min(ratio, std::max(0., headroom) * 1000.);
        return ratio;
    }
    double correct(double actual) {
        double dt = period * .001;
        // PI handles residual phase error on top of clock feed-forward.
        double error = actual - target;
        double raw = std::clamp(error * 650., -125., 125.);
        integral = std::clamp(integral + dt * std::clamp(error, -.18, .18) * 9., -100., 100.);
        double desired = feed + std::clamp(raw + integral, -125., 125.);
        ratio += std::clamp(desired - ratio, -400., 400.) * dt / (.24 + dt);
        return ratio;
    }
};
