#pragma once
#include "asio.hpp"
#include <new>

// The STA/driver lifetime is isolated from the UI, its HKCU and the render
// device. All three roles use the same EXE. PCM never touches the filesystem.
namespace asio {
struct handle {
    HANDLE h = nullptr;
    handle() = default;
    explicit handle(HANDLE value) : h(value) {
        if (!h)
            throw HRESULT_FROM_WIN32(GetLastError());
    }
    handle(const handle &) = delete;
    ~handle() {
        if (h)
            CloseHandle(h);
    }
};
struct mapping {
    capture_ring *data;
    explicit mapping(HANDLE h)
        : data(static_cast<capture_ring *>(
              MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(capture_ring)))) {
        if (!data)
            throw HRESULT_FROM_WIN32(GetLastError());
    }
    ~mapping() { UnmapViewOfFile(data); }
};
inline HRESULT helper(int argc, LPWSTR *args) {
    profile isolated;
    if (argc == 2)
        return configuration{}.run();
    if (argc != 6)
        return E_INVALIDARG;
    auto inherited = [&](int i) { return reinterpret_cast<HANDLE>(wcstoull(args[i], nullptr, 10)); };
    mapping shared(inherited(2));
    handle parent(OpenProcess(SYNCHRONIZE, FALSE, wcstoul(args[5], nullptr, 10)));
    return host(shared.data, inherited(4)).run(inherited(3), parent.h);
}
struct process {
    handle child;
    void launch(const wstring &args) {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        wstring line = L"\"" + wstring(path) + L"\" --asio-host" + args;
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(path, line.data(), nullptr, nullptr, !args.empty(), CREATE_NO_WINDOW, nullptr,
                            nullptr, &si, &pi))
            throw HRESULT_FROM_WIN32(GetLastError());
        CloseHandle(pi.hThread);
        child.h = pi.hProcess;
    }
    HRESULT join() {
        WaitForSingleObject(child.h, INFINITE);
        DWORD status;
        check(GetExitCodeProcess(child.h, &status));
        return HRESULT(status);
    }
};
struct connection {
    SECURITY_ATTRIBUTES attr{sizeof attr, nullptr, TRUE};
    handle shared{
        CreateFileMappingW(INVALID_HANDLE_VALUE, &attr, PAGE_READWRITE, 0, sizeof(capture_ring), nullptr)};
    handle stop{CreateEventW(&attr, TRUE, FALSE, nullptr)};
    handle ready{CreateEventW(&attr, FALSE, FALSE, nullptr)};
    mapping view{shared.h};
    process input;
    void start() {
        if (input.child.h) {
            CloseHandle(input.child.h);
            input.child.h = nullptr;
        }
        process prepare;
        prepare.launch(L"");
        check(prepare.join());
        if (WaitForSingleObject(stop.h, 0) == WAIT_OBJECT_0)
            return;
        new (view.data) capture_ring{};
        ResetEvent(ready.h);
        auto id = [](HANDLE h) { return L" " + std::to_wstring(uintptr_t(h)); };
        input.launch(id(shared.h) + id(stop.h) + id(ready.h) + L" " + std::to_wstring(GetCurrentProcessId()));
    }
    void close() {
        if (input.child.h)
            WaitForSingleObject(input.child.h, INFINITE);
    }
};
} // namespace asio
