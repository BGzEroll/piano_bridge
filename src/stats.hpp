#pragma once
#include "windows.hpp"
#include <array>

struct distribution {
    // Signed 10 us bins: loopback packets can be delivered before their presentation time.
    std::array<unsigned, 15001> bins{};
    double sum = 0, maximum = -1e9;
    unsigned count = 0;
    void add(double x) {
        ++count;
        sum += x;
        maximum = std::max(maximum, x);
        ++bins[std::clamp(int(x * 100 + 5000.5), 0, 15000)];
    }
    double percentile(double p) const {
        unsigned total = 0;
        for (unsigned i = 0; i < bins.size(); i++) {
            total += bins[i];
            if (total >= count * p)
                return i * .01 - 50;
        }
        return 100;
    }
    void print(FILE *f, const char *name) const {
        if (count)
            fprintf(f, "%s n=%u mean/p95/p99/max=%.4f/%.2f/%.2f/%.4f ms\n", name, count, sum / count,
                    percentile(.95), percentile(.99), maximum);
    }
};
