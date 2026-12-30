#include "audio_path.hpp"
#include <cstdlib>
#include <cstdio>
#include <source_location>

static void expect(bool ok, std::source_location where = std::source_location::current()) {
    if (!ok) {
        fprintf(stderr, "failed %u\n", where.line());
        std::abort();
    }
}

int main() {
    audio_path p(48000, 48000, 480, 480);
    double time = 10000;
    auto packet = [&](uint64_t pos, double stamp, bool gap = false, bool bad = false) {
        time += 10;
        return p.arrive(pos, 480, stamp, time, gap, bad);
    };
    auto &c = p.control;
    auto &r = p.ring;
    auto seed = [&] {
        for (int i = 0; i < 1800; i++) {
            expect(!packet(i * 480, 1000 + i * 9.997));
            c.plan(time, time, i * 9.999);
            p.predicted = time + 10;
        }
        expect(c.feed > 350 && c.input_rate.ppm > 290 && c.output_rate.ppm < -90);
        r.push(960, [](int) { return frame{1, -1}; });
        expect(r.pull(480, 20, 120, [](int, frame) {}));
        expect(r.pull(240, 20, 120, [](int, frame) {}));
    };
    auto clean = [&] {
        expect(c.input_rate.ppm == 0 && c.output_rate.ppm == 0 && c.feed == 0 && c.guard == 0);
        expect(c.input.epoch == time && !c.ref && !c.output.epoch && !p.predicted);
        expect(!r.playing_now() && !r.frames() && !r.ppm);
        r.push(960, [](int) { return frame{}; });
        expect(r.pull(480, 20, 0, [](int, frame x) { expect(x.l == 0 && x.r == 0); }));
        c.plan(time, time, 10);
        expect(std::isfinite(c.correct(c.target)));
        p.reset();
    };
    for (auto pos : {1802, 1754, 0}) { // Includes an exact -450 ms position step.
        seed();
        expect(packet(pos * 480, 19000));
        clean();
    }
    seed();
    time += 500;
    expect(packet(1800 * 480, 19500));
    clean();
    seed();
    expect(packet(1800 * 480, 18995, true));
    clean();
    expect(!packet(0, 1000, true));
    expect(!packet(480, 1000));
    expect(!packet(960, 0));
    expect(!packet(0, 1, false, true));
    expect(!packet(1920, 900000));
    expect(!packet(2400, 1050) && p.stamp == 1050);
    expect(!packet(2880, 200));
    expect(packet(3360, 210));
    clean();
    expect(!phase_control(3, 10, 1).optimize && phase_control(10, 10, 1).optimize);
    // At 2x upsampling the last fractional phase must not read unwritten data.
    resampler up(24000, 48000);
    up.push(up.lookahead() + 2, [](int) { return frame{}; });
    expect(up.pull(2, 0, 0, [](int, frame) {}));
    expect(!up.pull(3, 0, 0, [](int, frame) {}));
    puts("segment, clock, timestamp and FIR recovery passed");
}
