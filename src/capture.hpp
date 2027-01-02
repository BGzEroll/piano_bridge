#pragma once
#include "windows.hpp"

struct pcm_format {
    unsigned rate;
    WORD bits, valid;
    bool operator==(const pcm_format &) const = default;
    WAVEFORMATEXTENSIBLE wave(bool legacy) const {
        WAVEFORMATEXTENSIBLE f{};
        WORD stride = bits / 4;
        f.Format = {WORD(legacy ? WAVE_FORMAT_PCM : WAVE_FORMAT_EXTENSIBLE),
                    2,
                    rate,
                    rate * stride,
                    stride,
                    bits,
                    WORD(legacy ? 0 : 22)};
        f.Samples.wValidBitsPerSample = valid;
        f.dwChannelMask = 3;
        f.SubFormat = {WAVE_FORMAT_PCM, 0, 0x10, {128, 0, 0, 170, 0, 56, 155, 113}};
        return f;
    }
};

// The device property is a preference. Exclusive support still has to be
// queried separately for the extensible and the legacy stereo descriptors.
inline vector<pcm_format> candidates(const wstring &id, unsigned mix) {
    pcm_format native{};
    ComPtr<IMMDevice> device;
    check(enumerator()->GetDevice(id.c_str(), &device));
    ComPtr<IPropertyStore> store;
    check(device->OpenPropertyStore(STGM_READ, &store));
    PROPVARIANT v{};
    if (SUCCEEDED(store->GetValue(PKEY_AudioEngine_DeviceFormat, &v)) && v.vt == VT_BLOB &&
        v.blob.cbSize >= sizeof(WAVEFORMATEX)) {
        auto w = reinterpret_cast<WAVEFORMATEX *>(v.blob.pBlobData);
        native.rate = w->nSamplesPerSec;
        if (w->nChannels == 2 &&
            (w->wFormatTag == WAVE_FORMAT_PCM ||
             (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE && v.blob.cbSize >= sizeof(WAVEFORMATEXTENSIBLE) &&
              reinterpret_cast<WAVEFORMATEXTENSIBLE *>(w)->SubFormat.Data1 == WAVE_FORMAT_PCM))) {
            native.bits = w->wBitsPerSample;
            native.valid = WORD(valid_bits(w));
        }
    }
    PropVariantClear(&v);
    vector<pcm_format> formats;
    for (unsigned rate : {native.rate, mix, 48000u, 44100u, 96000u, 88200u, 192000u}) {
        if (!rate || std::any_of(formats.begin(), formats.end(), [&](auto f) { return f.rate == rate; }))
            continue;
        for (pcm_format f : {pcm_format{rate, 32, 32}, {rate, 32, 24}, {rate, 24, 24}, {rate, 16, 16}}) {
            if (f == native)
                formats.insert(formats.begin(), f);
            else
                formats.push_back(f);
        }
    }
    return formats;
}

inline bool format_error(HRESULT hr) {
    return hr == AUDCLNT_E_UNSUPPORTED_FORMAT || hr == E_INVALIDARG;
}
inline bool period_error(HRESULT hr) {
    return hr == AUDCLNT_E_INVALID_DEVICE_PERIOD || hr == AUDCLNT_E_BUFFER_SIZE_ERROR ||
           hr == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED;
}

template <class Visit>
void supported_formats(IAudioClient *client, const wstring &id, unsigned mix, Visit visit) {
    for (auto f : candidates(id, mix)) {
        for (bool legacy : {false, true}) {
            if (legacy && f.valid != f.bits)
                continue;
            auto wave = f.wave(legacy);
            auto hr = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &wave.Format, nullptr);
            if (hr == S_OK) {
                if (visit(wave))
                    return;
            } else if (!format_error(hr))
                check(hr);
        }
    }
}

template <class Client, class Activate>
HRESULT open_exclusive(Client &client, Activate create, WAVEFORMATEX &w, REFERENCE_TIME minimum) {
    auto initialize = [&](REFERENCE_TIME span) {
        client.Reset();
        client = create();
        return client->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, span, span,
                                  &w, nullptr);
    };
    auto duration = [&](UINT32 frames) {
        // WASAPI reports alignment in frames, but takes a 100 ns duration.
        return (10000000LL * frames + w.nSamplesPerSec / 2) / w.nSamplesPerSec;
    };
    HRESULT hr = initialize(minimum);
    if (hr == AUDCLNT_E_INVALID_DEVICE_PERIOD || hr == AUDCLNT_E_BUFFER_SIZE_ERROR)
        hr = initialize(duration(UINT32(minimum * w.nSamplesPerSec / 10000000) + 1));
    if (hr == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
        UINT32 frames;
        check(client->GetBufferSize(&frames));
        hr = initialize(duration(frames));
    }
    return hr;
}

// Some USB drivers accept a fractional minimum period but deliver several
// short buffers together on the endpoint's normal clock. Only retry a
// measured burst cadence, and only if it maps to a whole number of frames.
struct capture_trial {
    unsigned packets = 0, irregular = 0, burst = 0;
    double last = 0, longest = 0;
    void observe(double t, double expected, bool broken) {
        double dt = t - last;
        if (packets > 2) {
            if (dt < .45 * expected)
                ++burst;
            longest = std::max(longest, dt);
            if (broken || dt < .45 * expected || dt > 1.8 * expected)
                ++irregular;
        }
        last = t;
        ++packets;
    }
    bool batched(REFERENCE_TIME normal, unsigned rate) const {
        return burst >= 2 && normal <= 100000 && normal * rate % 10000000 == 0 &&
               std::abs(longest - normal * .0001) < 1;
    }
};

inline float decode_pcm(const BYTE *p, int bytes, int valid) {
    int32_t x = 0;
    memcpy(reinterpret_cast<BYTE *>(&x) + 4 - bytes, p, bytes);
    x &= UINT32_MAX << (32 - valid);
    return x / 2147483648.f;
}
