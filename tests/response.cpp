#include "resampler.hpp"
#include <cstdio>

double response(int input, int output, int hz) {
    resampler r(input, output, 0);
    int lead = r.lookahead();
    int n = output / 10;
    int count = ceil(n * r.ratio() + lead);
    double freq = 2 * std::numbers::pi * hz;
    r.push(count, [&](int i) { return frame{float(sin(freq * i / input)), 0}; });
    double energy = 0, error = 0;
    int samples = 0;
    r.pull(n, 0, 0, [&](int j, frame f) {
        if (j < 128)
            return;
        double ideal = sin(freq * j / output);
        energy += f.l * f.l;
        error += (f.l - ideal) * (f.l - ideal);
        samples++;
    });
    double db = 10 * log10(2 * energy / samples);
    printf("%d->%d %d Hz gain=%.4f dB residual=%.2f dB\n", input, output, hz, db,
           10 * log10(2 * error / samples));
    return db;
}
int main() {
    for (int hz : {997, 10000, 18000, 20000})
        response(44100, 48000, hz);
    for (int hz : {997, 18000, 24000, 30000})
        response(96000, 44100, hz);
}
