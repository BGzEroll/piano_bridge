#pragma once
#include <psapi.h>
struct experiment {
    double advance = -1, deadline = .72, reserve = 1.5;
    int stall = 0, policy = 0, exclusive = 0;
    bool adapt = true, no_mmcss = false;
} opt;
double thread_ms() {
    FILETIME a, b, c, d;
    GetThreadTimes(GetCurrentThread(), &a, &b, &c, &d);
    return (c.dwHighDateTime * 4294967296. + c.dwLowDateTime + d.dwHighDateTime * 4294967296. +
            d.dwLowDateTime) *
           .0001;
}
struct logbook {
    HRESULT init_hr = 0;
    struct prediction {
        double ref, deadline, pressure, next;
    };
    vector<prediction> deadlines;
    double begin = 0, cpu = 0, runtime = 0, in_rate = 0, out_rate = 0, in_period = 0, out_period = 0;
    std::atomic<DWORD> worker{};
    struct packet {
        double arrival, qpc;
        UINT64 position, index;
        UINT32 n;
        DWORD flags, cpu;
    };
    struct signal {
        double t;
        DWORD kind, cpu;
    };
    struct block {
        double wake, last, before, release, end, expected, fill, remaining, ppm, backoff, advance, pos, qpc;
        UINT64 written, samples;
        UINT32 n, pad;
        int under, over, gap, late, ok, playing;
        DWORD cpu;
    };
    vector<packet> input;
    vector<signal> wake;
    vector<block> render;
    void init(int s) {
        deadlines.reserve(200 * s);
        input.reserve(1200 * s);
        wake.reserve(1800 * s);
        render.reserve(200 * s);
    }
    void save() {
        printf("exclusive_hr=%08lx policy=%d\n", init_hr, opt.policy);
        auto file = fopen("prediction.csv", "w");
        fprintf(file, "ref,deadline,pressure,next\n");
        for (auto p : deadlines)
            fprintf(file, "%.5f,%.5f,%.4f,%.5f\n", p.ref, p.deadline, p.pressure, p.next);
        fclose(file);
        PROCESS_MEMORY_COUNTERS pm{};
        GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm);
        auto f = fopen("meta.txt", "w");
        fprintf(f, "%.4f %.0f %.0f %.6f %.6f %.4f %lu %lu\n", begin, in_rate, out_rate, in_period, out_period,
                runtime - cpu, DWORD(pm.WorkingSetSize / 1024), DWORD(pm.PeakWorkingSetSize / 1024));
        fclose(f);
        f = fopen("in.csv", "w");
        fprintf(f, "arrival,qpc,position,index,n,flags,cpu\n");
        for (auto p : input)
            fprintf(f, "%.5f,%.4f,%llu,%llu,%u,%lu,%lu\n", p.arrival, p.qpc, p.position, p.index, p.n,
                    p.flags, p.cpu);
        fclose(f);
        f = fopen("wake.csv", "w");
        fprintf(f, "t,kind,cpu\n");
        for (auto p : wake)
            fprintf(f, "%.5f,%lu,%lu\n", p.t, p.kind, p.cpu);
        fclose(f);
        f = fopen("out.csv", "w");
        fprintf(f, "wake,last,before,release,end,expected,fill,remaining,ppm,backoff,advance,pos,qpc,written,"
                   "samples,n,pad,under,over,gap,late,ok,playing,cpu\n");
        for (auto b : render)
            fprintf(f,
                    "%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%.4f,%.5f,%.0f,%.4f,%llu,%llu,%u,%u,%d,%d,%"
                    "d,%d,%d,%d,%lu\n",
                    b.wake, b.last, b.before, b.release, b.end, b.expected, b.fill, b.remaining, b.ppm,
                    b.backoff, b.advance, b.pos, b.qpc, b.written, b.samples, b.n, b.pad, b.under, b.over,
                    b.gap, b.late, b.ok, b.playing, b.cpu);
        fclose(f);
    }
} trace;
