#pragma once
#include <winternl.h>
// Sample only our own worker. Discard the system snapshot in memory.
struct sampler {
    struct row {
        double now;
        ULONG switches, state, reason;
        LONG priority;
    };
    std::atomic<bool> done{};
    vector<row> rows;
    std::thread watcher;
    void start(DWORD tid) {
        watcher = std::thread([this, tid] {
            auto query = (decltype(&NtQuerySystemInformation))(void *)GetProcAddress(
                GetModuleHandle(L"ntdll.dll"), "NtQuerySystemInformation");
            vector<BYTE> memory(2 << 20);
            while (!done) {
                ULONG need = 0;
                auto status = query(SystemProcessInformation, memory.data(), memory.size(), &need);
                if (status < 0 && need > memory.size()) {
                    memory.resize(need + 256 * 1024);
                    continue;
                }
                if (status < 0)
                    break;
                auto p = (SYSTEM_PROCESS_INFORMATION *)memory.data();
                for (;;) {
                    if ((ULONG_PTR)p->UniqueProcessId == GetCurrentProcessId()) {
                        auto t = (SYSTEM_THREAD_INFORMATION *)(p + 1);
                        for (ULONG j = 0; j < p->NumberOfThreads; j++)
                            if ((ULONG_PTR)t[j].ClientId.UniqueThread == tid) {
                                rows.push_back({now(), t[j].Reserved3, t[j].ThreadState, t[j].WaitReason,
                                                t[j].Priority});
                                break;
                            }
                        break;
                    }
                    if (!p->NextEntryOffset)
                        break;
                    p = (SYSTEM_PROCESS_INFORMATION *)((BYTE *)p + p->NextEntryOffset);
                }
                Sleep(500);
            }
        });
    }
    ~sampler() {
        done = true;
        if (watcher.joinable())
            watcher.join();
        auto f = fopen("worker.csv", "w");
        fprintf(f, "time,cs,state,reason,priority\n");
        for (auto r : rows)
            fprintf(f, "%.4f,%lu,%lu,%lu,%ld\n", r.now, r.switches, r.state, r.reason, r.priority);
        fclose(f);
    }
};
