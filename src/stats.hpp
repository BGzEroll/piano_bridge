#pragma once
#include "windows.hpp"
#include <array>

struct distribution {
    // 10 us bins for timing, with an exact maximum beyond the last bin.
    std::array<unsigned, 10001> bins{};
    double sum = 0, maximum = 0;
    unsigned count = 0;
    void add(double x) {
        if (x < 0)
            return;
        ++count;
        sum += x;
        maximum = std::max(maximum, x);
        ++bins[std::min(10000, int(x * 100 + .5))];
    }
    double percentile(double p) const {
        unsigned total = 0;
        for (unsigned i = 0; i < bins.size(); i++) {
            total += bins[i];
            if (total >= count * p)
                return i * .01;
        }
        return 100;
    }
    void print(FILE *f, const char *name) const {
        if (count)
            fprintf(f, "%s n=%u mean/p95/p99/max=%.4f/%.2f/%.2f/%.4f ms\n", name, count, sum / count,
                    percentile(.95), percentile(.99), maximum);
    }
};
