#include "instrumented.hpp"
#include "pilot.hpp"
#include "sampler.hpp"
int main(int argc, char **argv) {
    if (argc < 9)
        return 2;
    apartment com;
    int id = atoi(argv[1]), s = atoi(argv[2]), pause = atoi(argv[8]);
    opt.advance = atof(argv[3]);
    opt.deadline = atof(argv[4]);
    opt.reserve = atof(argv[5]);
    opt.adapt = atoi(argv[6]);
    opt.no_mmcss = atoi(argv[7]);
    if (argc > 9)
        opt.policy = atoi(argv[9]);
    if (argc > 10)
        opt.exclusive = atoi(argv[10]);
    if (argc > 11)
        opt.stall = atoi(argv[11]);
    auto d = devices().at(id);
    auto dest = default_out();
    if (d.id == dest || s < 1)
        return 2;
    trace.init(s + 2);
    int result = 0;
    auto audio = std::make_unique<audio_engine>(audio_config{d, dest, false, !d.playback});
    Sleep(250);
    sampler sample;
    sample.start(trace.worker);
    try {
        if (d.playback && pause >= 0)
            pilot::run(d.id, dest, s, pause, audio.get());
        else
            Sleep(s * 1000);
    } catch (HRESULT hr) {
        printf("pilot failed %08lx\n", hr);
        result = 1;
    }
    Sleep(65);
    audio->finish();
    trace.save();
    auto f = fopen("report.txt", "w");
    audio->stats.report(f);
    fclose(f);
    auto &a = audio->stats;
    printf("hr=%08lx time=%.3f under=%d over=%d gap=%d late=%d frames=%zu\n", a.error.load(), a.seconds,
           a.under, a.over, a.gap, a.late, trace.render.size());
    return result || a.error.load() || !a.samples;
}
