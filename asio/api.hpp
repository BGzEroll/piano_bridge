#pragma once
#include "windows.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
// x64 COM slot declarations only. No vendor implementation or SDK in the tree.
namespace asio {
constexpr GUID cls = {0x232685c6, 0x6548, 0x49d8, {0x84, 0x6d, 0x41, 0x41, 0xa3, 0xef, 0x75, 0x60}};
constexpr GUID settings_id = {0xa26078c5, 0x2840, 0x4726, {0xb4, 0x27, 0xe6, 0x0f, 0xc8, 0xfe, 0xe4, 3}};
struct settings : IUnknown {
    virtual DWORD version() = 0;
    virtual void enumerate() = 0;
    virtual void callback(BOOL (*)(void *), void *) = 0;
    virtual long dev(long, long, void *, long) = 0;
    virtual long dev_set(long, long, void *, long) = 0;
    virtual long iface(long, long, long, void *, long) = 0;
    virtual long iface_set(long, long, long, void *, long) = 0;
    virtual long pin(long, long, long, long, void *, long) = 0;
    virtual long pin_set(long, long, long, long, void *, long) = 0;
};
#pragma pack(push, 4)
struct wide {
    uint32_t hi, lo;
    double number() const { return hi * 4294967296. + lo; }
};
struct timeinfo {
    long spare[4];
    double speed;
    wide clock, pos;
    double rate;
    unsigned flags;
    char reserve[12];
    char code[84];
};
struct channel {
    long id, input, active, group, type;
    char name[32];
};
struct buffers {
    long input, id;
    void *data[2];
};
struct callbacks {
    void (*flip)(long, long);
    void (*rate)(double);
    long (*message)(long, long, void *, double *);
    timeinfo *(*timed)(timeinfo *, long, long);
};
#pragma pack(pop)
struct driver : IUnknown {
    virtual long init(void *) = 0;
    virtual void name(char *) = 0;
    virtual long version() = 0;
    virtual void error(char *) = 0;
    virtual long start() = 0;
    virtual long stop() = 0;
    virtual long channels(long *, long *) = 0;
    virtual long latency(long *, long *) = 0;
    virtual long limits(long *, long *, long *, long *) = 0;
    virtual long accepts(double) = 0;
    virtual long rate(double *) = 0;
    virtual long set_rate(double) = 0;
    virtual long sources(void *, long *) = 0;
    virtual long select(long) = 0;
    virtual long position(wide *, wide *) = 0;
    virtual long info(channel *) = 0;
    virtual long create(buffers *, long, long, callbacks *) = 0;
    virtual long dispose() = 0;
    virtual long panel() = 0;
    virtual long future(long, void *) = 0;
    virtual long ready() = 0;
};
// Disposable profile scoped to this standalone host, including any driver Defaults.
struct profile {
    HKEY root{};
    profile() {
        auto r = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\PianoBridgeLab\\A4A", 0, nullptr,
                                 REG_OPTION_NON_VOLATILE, KEY_ALL_ACCESS, nullptr, &root, nullptr);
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
struct input {
    ComPtr<driver> d;
    ComPtr<settings> cfg;
    long n = 0, mode = 0, ni = 0, no = 0, preferred = 0, type = 0;
    bool configured = false;
    static BOOL enumerate(void *ptr) { return static_cast<input *>(ptr)->choose(); }
    BOOL choose() {
        for (int i = 0;; i++) {
            void *name = nullptr;
            if (cfg->dev(1, i, &name, sizeof name))
                break;
            const char *p = (const char *)name;
            std::string label = p && p[0] && p[1] == 0 ? utf8((wchar_t *)p) : p ? p : "";
            bool piano = label.find("Roland Digital Piano") != std::string::npos;
            DWORD flags = 0;
            auto hr = cfg->dev(0, i, &flags, 4);
            printf("device=%d name=%s flags=%08lx hr=%lx\n", i, label.c_str(), flags, hr);
            if (hr)
                continue;
            DWORD enable = 0x80000000;
            bool active = false;
            for (int j = 0;; j++) {
                DWORD fl = 0;
                if (cfg->iface(0, i, j, &fl, 4))
                    break;
                bool use = false;
                for (int k = 0;; k++) {
                    DWORD a[6]{};
                    if (cfg->pin(0, i, j, k, &a[0], 4))
                        break;
                    for (int l = 1; l < 6; l++)
                        cfg->pin(l, i, j, k, &a[l], 4);
                    bool selected =
                        piano && a[1] == 2 && a[2] == 2 && a[3] == 24 && a[4] <= 44100 && a[5] >= 44100;
                    if (piano)
                        printf("pin=%d/%d flags=%08lx direction=%lu ch=%lu bits=%lu range=%lu-%lu\n", j, k,
                               a[0], a[1], a[2], a[3], a[4], a[5]);
                    if (n >= 0) {
                        DWORD v = (a[0] & ~enable) | (selected ? enable : 0);
                        if (cfg->pin_set(0, i, j, k, &v, 4))
                            return FALSE;
                    }
                    use |= selected;
                }
                active |= use;
                if (n >= 0) {
                    fl = (fl & ~enable) | (use ? enable : 0);
                    if (cfg->iface_set(0, i, j, &fl, 4))
                        return FALSE;
                }
            }
            if (n < 0)
                continue;
            flags = (flags & ~enable) | (active ? enable : 0);
            if (active) {
                flags &= ~0x260000u;
                if (mode & 1)
                    flags |= 0x200000;
                if (mode & 2)
                    flags |= 0x40000;
                printf("request_flags=%08lx\n", flags);
                if (n)
                    printf("size_set=%ld status=%lx\n", n, cfg->dev_set(11, i, &n, 4));
                for (int l : {7, 8, 9, 10, 11}) {
                    DWORD val = 0;
                    auto err = cfg->dev(l, i, &val, 4);
                    printf("prop=%d value=%lu hr=%lx\n", l, val, err);
                }
            }
            if (cfg->dev_set(0, i, &flags, 4))
                return FALSE;
            configured |= active;
        }
        return FALSE;
    }
    void open(int size, int option = 0) {
        n = size;
        mode = option;
        check(CoCreateInstance(cls, nullptr, CLSCTX_INPROC_SERVER, cls, (void **)d.GetAddressOf()));
        printf("driver OK\n");
        HRESULT hr = d->QueryInterface(settings_id, (void **)cfg.GetAddressOf());
        if (FAILED(hr))
            hr = CoCreateInstance(cls, nullptr, 1, settings_id, (void **)cfg.GetAddressOf());
        printf("private via class=%lx\n", hr);
        if (FAILED(hr))
            check(CoCreateInstance(settings_id, nullptr, 1, settings_id, (void **)cfg.GetAddressOf()));
        printf("ASIO4ALL version=%ld private=%lx\n", d->version(), cfg->version());
        if (!(option & 16))
            cfg->callback(enumerate, this);
        if (!d->init(GetDesktopWindow()))
            throw E_FAIL;
        if (!(option & 16))
            cfg->enumerate();
        else
            configured = true;
        cfg->callback(nullptr, nullptr);
        long a = 0, b = 0, step = 0;
        d->channels(&ni, &no);
        d->limits(&a, &b, &preferred, &step);
        printf("in=%ld out=%ld min=%ld max=%ld preferred=%ld step=%ld\n", ni, no, a, b, preferred, step);
        if (size < 0 || !(option & 16))
            return;
        if (preferred != size)
            throw E_INVALIDARG;
        for (long i = 0; i < no; i++) {
            channel ch{};
            ch.id = i;
            d->info(&ch);
            printf("out=%s active=%ld type=%ld\n", ch.name, ch.active, ch.type);
            if ((option & 16) && std::string(ch.name).find("Not Connected") == std::string::npos)
                throw E_FAIL;
        }
        if (!configured || ni != 2)
            throw E_INVALIDARG;
        for (int r : {8000, 16000, 22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000})
            printf("can_%d=%ld ", r, d->accepts(r));
        puts("");
        auto ret = d->set_rate(44100);
        double hz = 0;
        d->rate(&hz);
        printf("set_rate=%ld rate=%.2f\n", ret, hz);
        if (hz != 44100)
            throw E_FAIL;
        for (int i = 0; i < 2; i++) {
            channel ch{};
            ch.id = i;
            ch.input = 1;
            if (d->info(&ch))
                throw E_FAIL;
            printf("channel=%s type=%ld group=%ld\n", ch.name, ch.type, ch.group);
            if ((option & 16) && std::string(ch.name).find("Roland Digital Piano") == std::string::npos)
                throw E_FAIL;
            type = ch.type;
        }
    }
};
} // namespace asio
