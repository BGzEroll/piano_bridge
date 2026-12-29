#pragma once
#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <initguid.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <avrt.h>
#include <atomic>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>
#include <thread>
using Microsoft::WRL::ComPtr;
using std::vector;
using std::wstring;

inline void check(HRESULT hr) {
    if (FAILED(hr))
        throw hr;
}
struct apartment {
    apartment() { check(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); }
    ~apartment() { CoUninitialize(); }
};
struct event {
    HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ~event() { CloseHandle(h); }
    void signal() { SetEvent(h); }
};
// Signal at most once between frames. The UI disarms this while hidden.
struct ui_wake {
    event changed;
    std::atomic<bool> armed{};
    void signal() {
        if (armed.load(std::memory_order_relaxed) && armed.exchange(false))
            changed.signal();
    }
};

struct priority {
    DWORD index{};
    HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &index);
    ~priority() {
        if (task)
            AvRevertMmThreadCharacteristics(task);
    }
};
inline double now() {
    static double freq = []() {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return double(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000. / freq;
}
struct endpoint {
    wstring id, name;
    bool playback;
};
inline ComPtr<IMMDeviceEnumerator> enumerator() {
    ComPtr<IMMDeviceEnumerator> e;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e)));
    return e;
}
inline wstring device_id(IMMDevice *dev) {
    LPWSTR id;
    check(dev->GetId(&id));
    wstring s(id);
    CoTaskMemFree(id);
    return s;
}
inline wstring default_out() {
    ComPtr<IMMDevice> d;
    return SUCCEEDED(enumerator()->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)) ? device_id(d.Get())
                                                                                      : L"";
}
inline vector<endpoint> devices() {
    auto e = enumerator();
    vector<endpoint> result;
    for (auto flow : {eCapture, eRender}) {
        ComPtr<IMMDeviceCollection> list;
        check(e->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &list));
        UINT count;
        check(list->GetCount(&count));
        for (UINT i = 0; i < count; i++) {
            ComPtr<IMMDevice> d;
            check(list->Item(i, &d));
            ComPtr<IPropertyStore> store;
            check(d->OpenPropertyStore(STGM_READ, &store));
            PROPVARIANT name{};
            check(store->GetValue(PKEY_Device_FriendlyName, &name));
            result.push_back({device_id(d.Get()), name.pwszVal, flow == eRender});
            PropVariantClear(&name);
        }
    }
    return result;
}
inline vector<wstring> midi_names() {
    vector<wstring> names;
    for (UINT i = 0; i < midiInGetNumDevs(); i++) {
        MIDIINCAPSW c{};
        midiInGetDevCapsW(i, &c, sizeof c);
        names.emplace_back(c.szPname);
    }
    return names;
}
struct format {
    WAVEFORMATEX *w = nullptr;
    ~format() { CoTaskMemFree(w); }
    unsigned tag() const {
        return w->wFormatTag == WAVE_FORMAT_EXTENSIBLE
                   ? reinterpret_cast<WAVEFORMATEXTENSIBLE *>(w)->SubFormat.Data1
                   : w->wFormatTag;
    }
    wstring label() const {
        return std::to_wstring(w->nSamplesPerSec) + L" Hz / " + std::to_wstring(w->nChannels) + L" ch / " +
               (tag() == 3 ? L"F" : L"S") + std::to_wstring(w->wBitsPerSample);
    }
};
inline ComPtr<IAudioClient> activate(const wstring &id) {
    ComPtr<IMMDevice> d;
    check(enumerator()->GetDevice(id.c_str(), &d));
    ComPtr<IAudioClient> c;
    check(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)c.GetAddressOf()));
    return c;
}
inline std::string utf8(const wstring &w) {
    std::string r(WideCharToMultiByte(CP_UTF8, 0, w.data(), w.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), w.size(), r.data(), r.size(), nullptr, nullptr);
    return r;
}
inline void probe(FILE *log) {
    int i = 0;
    for (auto &d : devices()) {
        fprintf(log, "%d %s%s %s ", i++, d.playback ? "out" : "in", d.id == default_out() ? "*" : "",
                utf8(d.name).c_str());
        try {
            auto c = activate(d.id);
            format f;
            check(c->GetMixFormat(&f.w));
            REFERENCE_TIME a{}, b{};
            c->GetDevicePeriod(&a, &b);
            fprintf(log, "%s period=%.3f/%.3fms", utf8(f.label()).c_str(), a / 1e4, b / 1e4);
            ComPtr<IAudioClient3> v;
            if (SUCCEEDED(c.As(&v))) {
                UINT32 def{}, step{}, lo{}, hi{}, cur{};
                format current;
                v->GetSharedModeEnginePeriod(f.w, &def, &step, &lo, &hi);
                v->GetCurrentSharedModeEnginePeriod(&current.w, &cur);
                fprintf(log, " shared(default/step/min/max)=%u/%u/%u/%u current=%u %s", def, step, lo, hi,
                        cur, current.w ? utf8(current.label()).c_str() : "?");
            }
            for (unsigned rate : {44100, 48000, 88200, 96000, 192000}) {
                for (WORD bits : {16, 24, 32}) {
                    WAVEFORMATEX test = {
                        WAVE_FORMAT_PCM, f.w->nChannels, rate, 0, WORD(f.w->nChannels * bits / 8), bits, 0};
                    test.nAvgBytesPerSec = rate * test.nBlockAlign;
                    if (c->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &test, nullptr) == S_OK)
                        fprintf(log, " ex=%u/%d", rate, bits);
                }
            }
        } catch (HRESULT hr) {
            fprintf(log, " hr=%08lx", hr);
        }
        fputc('\n', log);
    }
    i = 0;
    for (auto &name : midi_names())
        fprintf(log, "MIDI in %d %s\n", i++, utf8(name).c_str());
}
