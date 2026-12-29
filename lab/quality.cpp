#include "resampler.hpp"
#include <chrono>
#include <cstdio>
using namespace std;

void test(int in, int out, int hz) {
    resampler r(in, out, 0);
    int settle = out / 100, n = out / 5;
    double w = 2 * numbers::pi * hz;
    r.push(int(ceil((n + settle) * r.ratio() + r.lookahead())),
           [&](int i) { return frame{float(.5 * sin(w * i / in)), 0}; });
    vector<double> values;
    values.reserve(n);
    auto start = chrono::steady_clock::now();
    double bleed = 0;
    bool ok = r.pull(n + settle, 0, 0, [&](int i, frame v) {
        if (i >= settle)
            values.push_back(v.l);
        bleed = max(bleed, fabs(double(v.r)));
    });
    if (!ok)
        abort();
    double ns = chrono::duration<double, nano>(chrono::steady_clock::now() - start).count() / (n + settle);
    double energy = 0, si = 0, co = 0;
    for (int i = 0; i < n; i++) {
        energy += values[i] * values[i];
        si += values[i] * sin(w * i / out);
        co += values[i] * cos(w * i / out);
    }
    double power = energy / n;
    double fitted = 2 * (si * si + co * co) / n / n;
    double residual = max(1e-30, power - fitted);
    printf("%d,%d,%d,%d,%.6f,%.6f,%.9g,%.4f\n", in, out, hz, r.lookahead(),
           10 * log10(max(1e-30, power) / .125), 10 * log10(residual / max(1e-30, fitted)), bleed, ns);
}
int main() {
    for (int in : {44100, 48000, 96000}) {
        int out = in == 96000 ? 44100 : 48000;
        for (int hz : {0, 100, 1000, 5000, 10000, 15000, 18000, 19000, 20000, 21000})
            test(in, out, hz);
        if (in == 96000)
            for (int hz : {23000, 24000, 26000, 30000, 35000, 40000})
                test(in, out, hz);
    }
}
