#pragma once
#include <cstdio>
#include "resampler.hpp"
// Diagnostic build: compare the first note before the system mixer.
// Discard all samples on exit. No file writes on the realtime path.
struct before_mix {
    frame samples[48000 * 6]{};
    unsigned count = 0;
    void push(frame x) {
        if (count < std::size(samples))
            samples[count++] = x;
    }
    void finish() {
        static frame ref[96000];
        auto f = fopen("out128.raw", "rb");
        if (!f)
            return;
        fread(ref, sizeof(frame), 96000, f);
        fclose(f);
        unsigned a = 0, b = 0;
        while (a < 93000 && fabs(ref[a].l) < .00022)
            ++a;
        while (b < count && fabs(samples[b].l) < .00022)
            ++b;
        if (a >= 93000 || b + 2048 > count)
            return;
        f = fopen("data/prefilter.txt", "a");
        for (int c = 0; c < 2; c++) {
            double best = -1, rms = 0;
            for (unsigned i = b > 128 ? b - 128 : 0; i < b + 128; i++) {
                double xy = 0, xx = 0, yy = 0;
                for (int j = 0; j < 1440; j++) {
                    double x = c ? samples[i + j].r : samples[i + j].l, y = c ? ref[a + j].r : ref[a + j].l;
                    xy += x * y;
                    xx += x * x;
                    yy += y * y;
                }
                double r = xy / sqrt(xx * yy + 1e-30);
                if (r > best) {
                    best = r;
                    rms = sqrt(xx / yy);
                }
            }
            fprintf(f, "channel=%d before_mix_corr=%.8f amplitude_ratio=%.8f\n", c, best, rms);
        }
        fclose(f);
    }
} tap;
