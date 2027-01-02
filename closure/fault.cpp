#include "audio.hpp"
#include <cstdio>
#include <cstdlib>
#include <string>

static std::string scenario;
static HRESULT fake(int argc, wchar_t **args) {
    BOOL managed = FALSE;
    IsProcessInJob(GetCurrentProcess(), nullptr, &managed);
    if (!managed || FindWindowW(L"Shell_TrayWnd", nullptr))
        return E_UNEXPECTED;
    if (argc == 2) {
        if (scenario == "config_hang" || scenario == "cancel" || scenario == "config_orphan")
            Sleep(INFINITE);
        if (scenario == "config_exit")
            return 11;
        return S_OK;
    }
    if (scenario == "start_hang")
        Sleep(INFINITE);
    if (scenario == "start_exit")
        return 10;
    auto val = [&](int i) { return (HANDLE)wcstoull(args[i], nullptr, 10); };
    asio::mapping m(val(2));
    int32_t buf[32]{};
    auto stop = val(3);
    auto ready = val(4);
    if (scenario == "reset") {
        FILE *f = fopen("data/reset-count.txt", "a");
        fprintf(f, "reset\n");
        fclose(f);
        return asio::reset_request;
    }
    if (scenario == "align")
        buf[0] = 1;
    uint64_t pos = 0;
    m.data->publish(buf, buf, pos, now());
    if (scenario == "step")
        m.data->publish(buf, buf, 17, now());
    SetEvent(ready);
    if (scenario == "stalled") {
        WaitForSingleObject(stop, 10000);
        return S_OK;
    }
    if (scenario == "exit") {
        Sleep(120);
        return E_UNEXPECTED;
    }
    if (scenario == "stop_hang") {
        WaitForSingleObject(stop, 10000);
        Sleep(INFINITE);
    }
    while (WaitForSingleObject(stop, 3) == WAIT_TIMEOUT) {
        for (int i = 0; i < 4; i++)
            m.data->publish(buf, buf, pos += packet_frames, now());
        if (m.data->armed.exchange(false))
            SetEvent(ready);
    }
    return S_OK;
}
static void orphan(bool setup) {
    asio::connection link;
    new (link.view.data) capture_ring{};
    link.launch(!setup);
    HANDLE duplicate = nullptr;
    HANDLE owner = OpenProcess(PROCESS_DUP_HANDLE, FALSE, atol(getenv("TEST_OWNER")));
    if (!DuplicateHandle(GetCurrentProcess(), link.child.h, owner, &duplicate, SYNCHRONIZE, FALSE, 0))
        ExitProcess(1);
    FILE *f = fopen("data/owned.tmp", "wb");
    fwrite(&duplicate, sizeof duplicate, 1, f);
    fclose(f);
    Sleep(140);
    // Abrupt termination of this test parent only. Bypass every destructor.
    TerminateProcess(GetCurrentProcess(), 77);
}
static bool crash(bool config) {
    auto pid = std::to_string(GetCurrentProcessId());
    SetEnvironmentVariableA("TEST_OWNER", pid.c_str());
    SetEnvironmentVariableA("PB_SCENARIO", config ? "config_orphan" : "start_hang");
    PROCESS_INFORMATION pi{};
    STARTUPINFOA si{};
    si.cb = sizeof si;
    char cmd[] = "fault.exe crash";
    if (!CreateProcessA("fault.exe", cmd, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                        &pi))
        return false;
    CloseHandle(pi.hThread);
    if (WaitForSingleObject(pi.hProcess, 2000) != 0)
        return false;
    DWORD status;
    GetExitCodeProcess(pi.hProcess, &status);
    CloseHandle(pi.hProcess);
    if (status != 77)
        return false;
    FILE *f = fopen("data/owned.tmp", "rb");
    if (!f)
        return false;
    HANDLE child = nullptr;
    fread(&child, sizeof child, 1, f);
    fclose(f);
    DeleteFileA("data/owned.tmp");
    bool ok = WaitForSingleObject(child, 1000) == WAIT_OBJECT_0;
    CloseHandle(child);
    return ok;
}
int main() {
    int argc;
    auto args = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (auto s = getenv("PB_SCENARIO"))
        scenario = s;
    if (argc > 1) {
        if (wstring(args[1]) == L"crash")
            orphan(scenario == "config_orphan");
        return fake(argc, args);
    }
    setbuf(stdout, nullptr);
    auto count = []() {
        DWORD n;
        GetProcessHandleCount(GetCurrentProcess(), &n);
        return n;
    };
    auto trial = [](const char *id, HRESULT expected, int ms = 0) {
        SetEnvironmentVariableA("PB_SCENARIO", id);
        double start = now();
        audio_engine engine;
        if (ms)
            Sleep(ms);
        else
            while (!engine.finished && now() - start < 7000)
                Sleep(10);
        engine.finish();
        double elapsed = now() - start;
        bool released = !engine.capture_process() || WaitForSingleObject(engine.capture_process(), 0) == 0;
        printf("%s hr=%08lx duration=%.2f released=%d resets=%d\n", id, engine.stats.error.load(), elapsed,
               released, engine.stats.diag->restarts);
        return released && expected == engine.stats.error.load() && elapsed < 7000;
    };
    bool ok = trial("normal", S_OK, 300);
    DWORD before = count();
    for (int i = 0; i < 8; i++)
        ok &= trial("rapid", S_OK, 20);
    DWORD after = count();
    printf("rapid_handles=%lu/%lu\n", before, after);
    for (auto id : {"config_hang", "start_hang"})
        ok &= trial(id, HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    ok &= trial("stop_hang", HRESULT_FROM_WIN32(ERROR_TIMEOUT), 300);
    ok &= trial("cancel", HRESULT_FROM_WIN32(ERROR_TIMEOUT), 200);
    ok &= trial("config_exit", E_FAIL);
    ok &= trial("start_exit", E_FAIL);
    ok &= trial("exit", E_UNEXPECTED);
    ok &= trial("reset", asio::reset_request);
    ok &= trial("stalled", asio::reset_request);
    ok &= trial("align", asio::no_input);
    ok &= trial("step", asio::no_input);
    for (bool config : {true, false}) {
        bool gone = crash(config);
        ok &= gone;
        printf("abrupt_parent_%s released=%d\n", config ? "config" : "capture", gone);
    }
    return !ok;
}
