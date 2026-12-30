#include "resampler.hpp"
#include <cstdio>
#include <cstdlib>

void response(int input, int output, int hz) {
    resampler r(input, output);
    int lead = r.lookahead();
    int n = output / 10;
    int count = ceil(n * r.ratio() + lead);
    double freq = 2 * std::numbers::pi * hz;
    r.push(count, [&](int i) { return frame{float(sin(freq * i / input)), 0}; });
    double energy = 0, reference = 0, error = 0;
    int samples = 0;
    r.pull(n, 0, 0, [&](int j, frame f) {
        if (f.r != 0)
            std::abort();
        if (j < 128)
            return;
        double ideal = sin(freq * j / output);
        reference += ideal * ideal;
        energy += f.l * f.l;
        error += (f.l - ideal) * (f.l - ideal);
        samples++;
    });
    double db = 10 * log10(energy / reference);
    printf("%d->%d %d Hz gain=%.4f dB residual=%.2f dB\n", input, output, hz, db,
           10 * log10(2 * error / samples));
    if (!samples || (hz <= 20000 ? !(fabs(db) < .05) : !(db < -95)))
        std::abort();
}
int main() {
    resampler r(44100, 48000);
    r.push(5000, [](int) { return frame{.75f, -.25f}; });
    if (!r.pull(4800, 0, 0, [](int i, frame x) {
            if (i >= 128 && (fabs(x.l - .75) > 1e-6 || fabs(x.r + .25) > 1e-6))
                std::abort();
        }))
        std::abort();
    for (int hz : {997, 10000, 18000, 20000})
        response(44100, 48000, hz);
    for (int hz : {997, 18000, 24000, 30000})
        response(96000, 44100, hz);
}
