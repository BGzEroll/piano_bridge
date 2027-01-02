#include "resampler.hpp"
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <cstring>
int main(int argc, char **argv) {
    if (argc < 3)
        return 1;
    using clk = std::chrono::steady_clock;
    resampler r(44100, 48000);
    auto file = fopen(argv[1], "rb");
    if (!file)
        return 2;
    std::vector<frame> data(44100 * 24);
    auto len = fread(data.data(), sizeof(frame), data.size(), file);
    fclose(file);
    int steps = (len - r.lookahead()) / 441;
    std::vector<frame> result(480 * steps);
    auto step = [&](int k, double error) {
        int n = k ? 441 : 441 + r.lookahead();
        int offset = k ? 441 * k + r.lookahead() : 0;
        r.push(n, [&](int i) { return data[offset + i]; });
        if (!r.pull(480, 0, error, [&](int j, frame f) { result[480 * k + j] = f; }))
            std::abort();
    };
    for (int i = 0; i < steps; i++)
        step(i, 0);
    file = fopen(argv[2], "wb");
    fwrite(result.data(), sizeof(frame), result.size(), file);
    fclose(file);
    double sum = 0;
    for (int n = 0; n < 20; n++) {
        r.new_segment();
        auto start = clk::now();
        for (int i = 0; i < steps; i++)
            step(i, 0);
        sum += std::chrono::duration<double, std::micro>(clk::now() - start).count();
    }
    printf("n=%d us_per_block=%.4f under=%d over=%d\n", steps, sum / 20 / steps, r.under, r.over);
}
