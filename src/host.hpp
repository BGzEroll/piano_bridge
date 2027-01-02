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
    if (argc != 5)
        return E_INVALIDARG;
    auto inherited = [&](int i) { return reinterpret_cast<HANDLE>(wcstoull(args[i], nullptr, 10)); };
    mapping shared(inherited(2));
    return host(shared.data, inherited(4)).run(inherited(3));
}

struct attributes {
    vector<BYTE> storage;
    LPPROC_THREAD_ATTRIBUTE_LIST list;
    explicit attributes(DWORD count) {
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, count, 0, &bytes);
        storage.resize(bytes);
        list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(list, count, 0, &bytes))
            throw HRESULT_FROM_WIN32(GetLastError());
    }
    void set(DWORD_PTR which, void *value, SIZE_T size) {
        if (!UpdateProcThreadAttribute(list, 0, which, value, size, nullptr, nullptr))
            throw HRESULT_FROM_WIN32(GetLastError());
    }
    ~attributes() { DeleteProcThreadAttributeList(list); }
};

// No Explorer or notification area on this non-interactive desktop. Both
// helpers start here, before the ASIO DLL can create its first window.
struct driver_desktop {
    wstring name = L"PianoBridge.ASIO." + std::to_wstring(GetCurrentProcessId());
    HDESK desk = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    driver_desktop() {
        if (!desk)
            throw HRESULT_FROM_WIN32(GetLastError());
    }
    ~driver_desktop() { CloseDesktop(desk); }
};

struct connection {
    SECURITY_ATTRIBUTES attr{sizeof attr, nullptr, TRUE};
    handle shared{
        CreateFileMappingW(INVALID_HANDLE_VALUE, &attr, PAGE_READWRITE, 0, sizeof(capture_ring), nullptr)};
    // stop cancels the whole engine; halt releases only this driver instance.
    handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    handle halt{CreateEventW(&attr, TRUE, FALSE, nullptr)};
    handle ready{CreateEventW(&attr, FALSE, FALSE, nullptr)};
    mapping view{shared.h};
    handle job{CreateJobObjectW(nullptr, nullptr)};
    handle child;
    driver_desktop desktop;

    connection() {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &info, sizeof info))
            throw HRESULT_FROM_WIN32(GetLastError());
    }
    void launch(bool capture) {
        // Associate at creation, with no window where an orphan could start.
        attributes attrs(capture ? 2 : 1);
        attrs.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, &job.h, sizeof(HANDLE));
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(nullptr, path, MAX_PATH);
        wstring line = L"\"" + wstring(path) + L"\" --asio-host";
        HANDLE inherited[] = {shared.h, halt.h, ready.h};
        if (capture) {
            attrs.set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof inherited);
            for (auto h : inherited)
                line += L" " + std::to_wstring(uintptr_t(h));
        }
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof si;
        si.StartupInfo.lpDesktop = desktop.name.data();
        si.lpAttributeList = attrs.list;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(path, line.data(), nullptr, nullptr, capture,
                            CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                            &si.StartupInfo, &pi))
            throw HRESULT_FROM_WIN32(GetLastError());
        CloseHandle(pi.hThread);
        if (child.h)
            CloseHandle(child.h);
        child.h = pi.hProcess;
    }
    HRESULT status() const {
        DWORD code;
        if (!GetExitCodeProcess(child.h, &code))
            return HRESULT_FROM_WIN32(GetLastError());
        return code == 0 || FAILED(HRESULT(code)) ? HRESULT(code) : E_FAIL;
    }
    HRESULT close() {
        SetEvent(halt.h);
        if (!child.h || WaitForSingleObject(child.h, 1000) == WAIT_OBJECT_0)
            return S_OK;
        if (!TerminateJobObject(job.h, ERROR_TIMEOUT))
            return HRESULT_FROM_WIN32(GetLastError());
        WaitForSingleObject(child.h, 500);
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }
    HRESULT start() {
        for (bool capture : {false, true}) {
            if (WaitForSingleObject(stop.h, 0) == WAIT_OBJECT_0)
                return S_FALSE;
            if (capture) {
                new (view.data) capture_ring{};
                ResetEvent(ready.h);
                ResetEvent(halt.h);
            }
            launch(capture);
            HANDLE events[] = {stop.h, child.h, ready.h};
            DWORD w = WaitForMultipleObjects(capture ? 3 : 2, events, FALSE, 4000);
            if (w == 0)
                return S_FALSE;
            if (w == 2)
                return S_OK;
            if (w == WAIT_TIMEOUT)
                return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
            if (w != 1)
                return HRESULT_FROM_WIN32(GetLastError());
            HRESULT hr = status();
            if (FAILED(hr))
                return hr;
            if (capture)
                return E_FAIL;
        }
        return E_FAIL;
    }
};
} // namespace asio
