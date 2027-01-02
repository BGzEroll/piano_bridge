#pragma once
#include "asio_api.hpp"
#include "packets.hpp"
#include <bit>
namespace asio {
constexpr HRESULT reset_request = MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x201);
constexpr HRESULT no_input = MAKE_HRESULT(SEVERITY_ERROR, FACILITY_ITF, 0x202);

// HKCU redirection is process-wide. Only the ASIO helper ever uses it.
// Configuration is committed on COM shutdown and loaded on the next launch.
struct profile {
    HKEY root{};
    profile() {
        auto r = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\PianoBridge\\ASIO", 0, nullptr, 0,
                                 KEY_ALL_ACCESS, nullptr, &root, nullptr);
        if (!r)
            r = RegOverridePredefKey(HKEY_CURRENT_USER, root);
        if (r)
            throw HRESULT_FROM_WIN32(r);
        check(CoInitialize(nullptr));
    }
    ~profile() {
        CoUninitialize();
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
        RegCloseKey(root);
    }
};
inline ComPtr<driver> instance() {
    ComPtr<driver> d;
    check(CoCreateInstance(cls, nullptr, CLSCTX_INPROC_SERVER, cls, (void **)d.GetAddressOf()));
    return d;
}
// In ASIO4ALL 2.22 LOW_CPU is inverted and belongs to the application,
// not to the Roland device. This is the vendor's executable-path key.
inline void low_power(bool configure) {
    char path[MAX_PATH];
    if (!GetModuleFileNameA(nullptr, path, MAX_PATH))
        throw HRESULT_FROM_WIN32(GetLastError());
    uint32_t key = 0;
    for (const unsigned char *p = (unsigned char *)path; *p; ++p) {
        unsigned rotation = (key - *p) & 31;
        key = std::rotr(key ^ *p, rotation);
    }
    wchar_t branch[96];
    swprintf(branch, 96, L"Software\\ASIO4ALL v2 by Wuschel\\%08X", key);
    constexpr DWORD disabled = 0x40000;
    DWORD flags{};
    auto read = [&] {
        DWORD bytes = sizeof flags;
        return RegGetValueW(HKEY_CURRENT_USER, branch, L"Flags", RRF_RT_REG_DWORD, nullptr, &flags, &bytes);
    };
    auto rc = read();
    if (configure && (rc == ERROR_FILE_NOT_FOUND || (!rc && (flags & disabled)))) {
        flags &= ~disabled;
        rc = RegSetKeyValueW(HKEY_CURRENT_USER, branch, L"Flags", REG_DWORD, &flags, sizeof flags);
        if (!rc)
            rc = read();
    }
    if (rc || (flags & disabled))
        throw no_input;
}
struct configuration {
    ComPtr<settings> cfg;
    HRESULT result = no_input;
    static BOOL enumerate(void *ptr) {
        auto &s = *static_cast<configuration *>(ptr);
        s.result = s.apply();
        return FALSE;
    }
    HRESULT apply() {
        unsigned selected = 0;
        constexpr DWORD enable = 0x80000000;
        for (int i = 0;; i++) {
            const char *name = nullptr;
            if (cfg->dev(1, i, &name, sizeof name))
                break;
            bool piano = name && std::strstr(name, "Roland Digital Piano");
            DWORD flags = 0;
            if (cfg->dev(0, i, &flags, 4))
                return E_FAIL;
            bool active = false;
            for (int j = 0;; j++) {
                DWORD fl = 0;
                if (cfg->iface(0, i, j, &fl, 4))
                    break;
                bool use = false;
                for (int k = 0;; k++) {
                    DWORD pin = 0, flow = 0, ch = 0, bits = 0;
                    if (cfg->pin(0, i, j, k, &pin, 4))
                        break;
                    if (cfg->pin(1, i, j, k, &flow, 4) || cfg->pin(2, i, j, k, &ch, 4) ||
                        cfg->pin(3, i, j, k, &bits, 4))
                        return E_FAIL;
                    bool capture = piano && flow == 2 && ch == 2 && bits == 24;
                    if (capture)
                        ++selected;
                    pin = (pin & ~enable) | (capture ? enable : 0);
                    DWORD actual{};
                    if (cfg->pin_set(0, i, j, k, &pin, 4) || cfg->pin(0, i, j, k, &actual, 4) ||
                        ((actual ^ pin) & enable))
                        return E_FAIL;
                    use |= capture;
                }
                fl = (fl & ~enable) | (use ? enable : 0);
                DWORD actual{};
                if (cfg->iface_set(0, i, j, &fl, 4) || cfg->iface(0, i, j, &actual, 4) ||
                    ((actual ^ fl) & enable))
                    return E_FAIL;
                active |= use;
            }
            flags = (flags & ~enable) | (active ? enable : 0);
            if (active) {
                // Ordinary synchronization and native rate, no forced SRC.
                flags &= ~0x220000u;
                DWORD size = packet_frames;
                if (cfg->dev_set(11, i, &size, 4))
                    return E_FAIL;
            }
            DWORD actual{}, size{};
            if (cfg->dev_set(0, i, &flags, 4) || cfg->dev(0, i, &actual, 4) || ((actual ^ flags) & enable) ||
                (active && ((actual & 0x220000u) || cfg->dev(11, i, &size, 4) || size != packet_frames)))
                return E_FAIL;
        }
        return selected == 1 ? S_OK : no_input;
    }
    HRESULT run() {
        auto d = instance();
        check(d->QueryInterface(settings_id, (void **)cfg.GetAddressOf()));
        cfg->callback(enumerate, this);
        if (!d->init(GetDesktopWindow())) {
            cfg->callback(nullptr, nullptr);
            return E_FAIL;
        }
        cfg->enumerate();
        cfg->callback(nullptr, nullptr);
        return result;
    }
};
struct host {
    inline static host *current = nullptr;
    ComPtr<driver> d;
    buffers channels[2] = {{1, 0, {}}, {1, 1, {}}};
    capture_ring *ring;
    HANDLE ready;
    event fault;
    std::atomic<HRESULT> error{};
    bool created = false, running = false;
    explicit host(capture_ring *r, HANDLE signal) : ring(r), ready(signal) { current = this; }
    ~host() {
        if (running)
            d->stop();
        if (created)
            d->dispose();
        d.Reset();
        current = nullptr;
    }
    static void fail(HRESULT hr) {
        current->error = hr;
        current->fault.signal();
    }
    static long message(long op, long value, void *, double *) {
        if (op == 1)
            return value == 2 || value == 3 || value == 4 || value == 5 || value == 15;
        if (op == 2)
            return 2;
        if (op == 3 || op == 4 || op == 5 || op == 15) {
            fail(reset_request);
            return 1;
        }
        return 0;
    }
    static void rate_changed(double hz) {
        if (hz != input_rate)
            fail(reset_request);
    }
    static void receive(long index, long) {
        auto &s = *current;
        const double t = now();
        wide pos{}, stamp{};
        if (s.d->position(&pos, &stamp)) {
            fail(reset_request);
            return;
        }
        s.ring->publish((const int32_t *)s.channels[0].data[index],
                        (const int32_t *)s.channels[1].data[index], pos.number(), t);
        if (s.ring->armed.load(std::memory_order_relaxed) && s.ring->armed.exchange(false))
            SetEvent(s.ready);
    }
    callbacks cb = {receive, rate_changed, message, nullptr};
    HRESULT run(HANDLE stop) {
        low_power(true);
        d = instance();
        if (!d->init(GetDesktopWindow()))
            return E_FAIL;
        long ni, no, low, high, size, step;
        if (d->channels(&ni, &no) || ni != 2)
            return no_input;
        if (d->set_rate(input_rate) || d->limits(&low, &high, &size, &step) || size != packet_frames)
            return no_input;
        auto validate_channels = [&](bool started) {
            for (long i = 0; i < ni + no; i++) {
                channel ch{};
                ch.id = i < ni ? i : i - ni;
                ch.input = i < ni;
                if (d->info(&ch))
                    return no_input;
                if (started && bool(ch.active) != bool(ch.input))
                    return no_input;
                if (ch.input) {
                    // ASIOSTInt32LSB: signed, left-aligned 24-bit stereo.
                    if (ch.type != 18 || !std::strstr(ch.name, "Roland Digital Piano"))
                        return no_input;
                } else if (!std::strstr(ch.name, "Not Connected"))
                    return no_input;
            }
            return S_OK;
        };
        check(validate_channels(false));
        if (d->create(channels, 2, packet_frames, &cb))
            return no_input;
        created = true;
        now();
        if (d->start())
            return no_input;
        running = true;
        double hz{};
        if (d->rate(&hz) || hz != input_rate || d->limits(&low, &high, &size, &step) || size != packet_frames)
            return no_input;
        check(validate_channels(true));
        low_power(false);
        // Only signal readiness once the stream is started and data arrives.
        ring->armed = true;
        HANDLE handles[] = {stop, fault.h};
        for (;;) {
            auto wait = MsgWaitForMultipleObjectsEx(2, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (wait == 0)
                return S_OK;
            if (wait == 1)
                return error.load();
            if (wait == WAIT_FAILED)
                return HRESULT_FROM_WIN32(GetLastError());
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
        }
    }
};
} // namespace asio
