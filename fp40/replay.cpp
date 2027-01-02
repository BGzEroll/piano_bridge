#include "phase.hpp"
#include "resampler.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <fstream>
using block = std::array<double, 25>;
// Replay paired blocks up to the first failure. Future live recovery would
// change both start phase and queue, so do not infer repeated failures.
void run(const std::vector<block> &rows, double ppm, double late, int filter) {
    phase_control c(10, 10, 48. / 44.1);
    double fifo = 59. / 44.1, cmd = 0, pred = 0, energy = 0, peak = 0, step = 0, min_margin = 10;
    double samples = 0, fail = -1;
    const char *why = "ok";
    double target = 0;
    int n = 0;
    for (size_t k = 0; k + 1 < rows.size(); k++) {
        auto &b = rows[k];
        if (!b[12])
            continue;
        double drift = ppm * n * 10e-6;
        double arrival = b[1] - drift + (n % 173 == 89 ? late : 0.);
        if (n == 0)
            c.arrive(0, arrival - 10, arrival - 10);
        c.plan(b[0], pred, (n + 1) * 10, true);
        c.arrive((n + 1) * 10, arrival, arrival);
        double margin = std::min(rows[k + 1][0] - (arrival + (b[3] - b[1])), c.deadline - arrival);
        min_margin = std::min(min_margin, margin);
        if (margin < 0 || fifo - 10 * cmd * 1e-6 < 48. / 44.1) {
            fail = n * .01;
            why = margin < 0 ? "deadline" : "lookahead";
            break;
        }
        double x = fifo - (c.input.epoch - c.ref);
        if (!n)
            target = x;
        double next = 0;
        if (filter == 0 || filter == 4)
            next = c.locked(x, filter == 4 ? 1.e6 : fifo - 49. / 44.1);
        if (filter == 1) {
            c.target = target;
            next = c.correct(x);
        }
        if (filter == 2)
            next = c.feed;
        fifo -= 10 * cmd * 1e-6;
        samples += 441 * (1 + cmd * 1e-6);
        step += pow(next - cmd, 2);
        energy += cmd * cmd;
        peak = std::max(peak, std::abs(cmd));
        cmd = next;
        pred = b[4] - 10;
        c.cost(b[21]);
        n++;
    }
    printf("%d,%g,%g,%d,%.3f,%s,%.6f,%.6f,%.6f,%.6f,%.6f,%.9f\n", filter, ppm, late, n, fail, why, min_margin,
           fifo, sqrt(energy / n), peak, sqrt(step / n), samples - 441. * n);
}
int main() {
    std::ifstream file("fp40/data/final/out.bin", std::ios::binary | std::ios::ate);
    if (!file)
        return 1;
    std::vector<block> rows(file.tellg() / sizeof(block));
    file.seekg(0);
    file.read((char *)rows.data(), rows.size() * sizeof(block));
    puts("mode,ppm,delay_ms,blocks,first_failure_s,reason,min_margin,fifo_end,rms_ppm,peak_ppm,step_rms,"
         "extra_frames");
    for (int mode : {0, 1, 2, 3, 4}) {
        for (double drift : {0., -.5, .5, -2., 2., -5., 5., -25., 25., -100., 100.})
            run(rows, drift, 0, mode);
        for (double late : {1., 1.4, 1.6, 2., 3.})
            run(rows, 0, late, mode);
    }
}
