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
    double ppm = 0;
    void add(double x, double time) {
        if (!n)
            first = x;
        if (x - first >= 250) {
            points[count++ % 64] = {sx / n, sy / n};
            n = 0;
            sx = sy = 0;
            first = x;
            if (count >= 5) {
                double fast = slope(std::min(12u, count));
                double slow = slope(std::min(64u, count));
                double diff = fast - slow;
                double blend = std::clamp((std::abs(diff) - 15.) / 100., 0., 1.);
                ppm = std::clamp(slow + diff * blend, -1500., 1500.);
            }
        }
        sx += x;
        sy += time - x;
        n++;
    }
};

// The fill error is measured on the predicted (continuous) input timeline.
// Average one second before steering. A small error with no measured drift
// should not pull the resampler away from its exact rational phase.
struct clock_sync {
    rate_observer input, output;
    uint64_t warm = 0;
    unsigned windows = 0;
    static double reserve(int ahead, double period) {
        // Allow 2.6 ms for batching. At most 4 ms of a shared quantum
        // may be borrowed from the next arrivals, leaving room for jitter.
        return ahead * 1000. / 44100 + 2.6 - std::min(4., period * .52);
    }
    double last = 0, edge = 0, elapsed = 0, sum = 0, command = 0, ppm = 0, baseline = 0;
    void arrive(double end_ms, double arrival) {
        if (warm && end_ms <= last)
            *this = {};
        input.add(end_ms, arrival);
        ++warm;
        if (!edge)
            edge = arrival;
        else {
            double dt = end_ms - last;
            edge += dt * (1. - input.ppm * 1e-6);
            edge += (arrival - edge) * std::max(1. / warm, dt / (125. + dt));
        }
        last = end_ms;
    }
    double correct(double ms, double error) {
        elapsed += ms;
        sum += error * ms;
        if (elapsed >= 1000) {
            // Learn the starting fractional FIFO offset instead of correcting
            // harmless quantization of the very first render wake.
            if (!windows)
                baseline = std::clamp(sum / elapsed, -.65, .65);
            double phase = sum / elapsed - baseline;
            double drift = ++windows >= 4 ? input.ppm - output.ppm : 0;
            // One millisecond of sustained excess corresponds to 200 ppm
            // removed over five seconds. Do not chase the USB batching ripple.
            double residual = phase - std::clamp(phase, -.35, .35);
            command =
                std::abs(drift) < 8 && residual == 0 ? 0 : drift + std::clamp(residual * 200., -250., 250.);
            elapsed = sum = 0;
        }
        ppm += (command - ppm) * ms / (480 + ms);
        return ppm;
    }
};
