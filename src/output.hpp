#pragma once
#include "windows.hpp"
#include "resampler.hpp"
struct shared_output {
    event ready;
    format fmt;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioClock> clock;
    UINT32 period{};
    UINT64 frequency{};

    unsigned rate() const { return fmt.w->nSamplesPerSec; }
    double ms(double n) const { return 1000 * n / rate(); }
    void open_output(const wstring &id) {
        client = activate(id);
        check(client->GetMixFormat(&fmt.w));
        auto w = fmt.w;
        if (w->nChannels < 2)
            throw HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        if (!((fmt.tag() == WAVE_FORMAT_IEEE_FLOAT && w->wBitsPerSample == 32) ||
              (fmt.tag() == WAVE_FORMAT_PCM &&
               (w->wBitsPerSample == 16 || w->wBitsPerSample == 24 || w->wBitsPerSample == 32))))
            throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
        ComPtr<IAudioClient3> v;
        check(client.As(&v));
        UINT32 def, step, hi;
        check(v->GetSharedModeEnginePeriod(w, &def, &step, &period, &hi));
        check(v->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, period, w, nullptr));
        check(client->SetEventHandle(ready.h));
        format current;
        check(v->GetCurrentSharedModeEnginePeriod(&current.w, &period));

        check(client->GetService(IID_PPV_ARGS(&clock)));
        check(clock->GetFrequency(&frequency));
    }
    void encode(BYTE *p, frame x) const {
        auto w = fmt.w;
        if (w->nChannels > 2)
            memset(p, 0, w->nBlockAlign);
        int bytes = w->wBitsPerSample / 8;
        if (fmt.tag() == WAVE_FORMAT_IEEE_FLOAT) {
            memcpy(p, &x, sizeof x);
            return;
        }
        unsigned bits = valid_bits(w);
        double scale = double(1u << (bits - 1));
        for (int c = 0; c < 2; ++c, p += bytes) {
            float a = c ? x.r : x.l;
            int32_t sample = int32_t(std::clamp(std::nearbyint(a * scale), -scale, scale - 1));
            uint32_t q = uint32_t(sample) << (32 - bits);
            memcpy(p, reinterpret_cast<BYTE *>(&q) + 4 - bytes, bytes);
        }
    }
};
