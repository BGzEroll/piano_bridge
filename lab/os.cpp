#include "windows.hpp"
#include <evntrace.h>
#include <pdh.h>
#include <cstdio>

// Probe only our own private-name kernel logger. Do not write any ETL.
int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    struct session {
        EVENT_TRACE_PROPERTIES p;
        wchar_t name[256];
    } s{};
    auto &p = s.p;
    p.Wnode.BufferSize = sizeof s;
    p.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    CoCreateGuid(&p.Wnode.Guid);
    p.Wnode.ClientContext = 1;
    p.LogFileMode = EVENT_TRACE_REAL_TIME_MODE | EVENT_TRACE_SYSTEM_LOGGER_MODE;
    p.EnableFlags = EVENT_TRACE_FLAG_CSWITCH | EVENT_TRACE_FLAG_DPC | EVENT_TRACE_FLAG_INTERRUPT |
                    EVENT_TRACE_FLAG_DISPATCHER;
    p.LoggerNameOffset = sizeof(p);
    TRACEHANDLE handle{};
    const wchar_t *name = L"PB-Latency-Study";
    ULONG err = StartTraceW(&handle, name, &p);
    printf("StartTrace kernel=%lu\n", err);
    if (!err)
        printf("ControlTrace stop=%lu\n", ControlTraceW(handle, name, &p, EVENT_TRACE_CONTROL_STOP));
    PDH_HQUERY q;
    PdhOpenQueryW(nullptr, 0, &q);
    const wchar_t *items[] = {
        L"\\Processor(_Total)\\% Processor Time", L"\\Processor(_Total)\\% DPC Time",
        L"\\Processor(_Total)\\% Interrupt Time", L"\\Processor(_Total)\\Interrupts/sec",
        L"\\System\\Context Switches/sec",        L"\\Processor(_Total)\\DPCs Queued/sec"};
    PDH_HCOUNTER ctr[6]{};
    for (int i = 0; i < 6; ++i)
        printf("pdh %d=%lx\n", i, PdhAddEnglishCounterW(q, items[i], 0, &ctr[i]));
    FILE *f = fopen("counter.csv", "w");
    fprintf(f, "qpc,cpu,dpc,isr,interrupts,switches,queued\n");
    PdhCollectQueryData(q);
    for (int j = 0; j < 10 * atoi(argv[1]); j++) {
        Sleep(100);
        PdhCollectQueryData(q);
        fprintf(f, "%.5f", now());
        for (auto &c : ctr) {
            PDH_FMT_COUNTERVALUE v{};
            auto r = PdhGetFormattedCounterValue(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, nullptr, &v);
            fprintf(f, ",%.6f", r ? -1 : v.doubleValue);
        }
        fputs("\n", f);
    }
    fclose(f);
    PdhCloseQuery(q);
}
