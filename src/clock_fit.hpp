#pragma once
#include <array>
#include <cmath>

// Fit position against QPC over the most recent ~32 seconds. Work with
// local time differences to keep the fit stable after long uptimes.
class clock_fit {
    struct point {
        double t, x;
    };
    std::array<point, 128> samples{};
    unsigned count = 0;
    double last = 0;

  public:
    double ppm = 0;
    void add(double time_ms, double pos_ms) {
        if (count && time_ms - last < 250)
            return;
        last = time_ms;
        samples[count++ % samples.size()] = {time_ms, pos_ms};
        if (count < 2)
            return;
        int n = std::min<unsigned>(count, samples.size());
        double t = 0, x = 0, tt = 0, tx = 0;
        for (int i = 0; i < n; i++) {
            double a = samples[i].t - time_ms, b = samples[i].x - pos_ms - a;
            t += a;
            x += b;
            tt += a * a;
            tx += a * b;
        }
        ppm = 1e6 * (n * tx - t * x) / (n * tt - t * t);
    }
};
