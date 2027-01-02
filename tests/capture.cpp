#include "audio.hpp"
#include <cstdio>
#include <cstdlib>

static void expect(bool ok) {
    if (!ok)
        std::abort();
}

struct fake_client {
    HRESULT result;
    UINT32 aligned;
    REFERENCE_TIME span = 0;
    HRESULT Initialize(AUDCLNT_SHAREMODE mode, DWORD flags, REFERENCE_TIME duration, REFERENCE_TIME period,
                       WAVEFORMATEX *w, LPCGUID) {
        expect(mode == AUDCLNT_SHAREMODE_EXCLUSIVE && flags == AUDCLNT_STREAMFLAGS_EVENTCALLBACK);
        expect(duration == period && w->nChannels == 2);
        span = period;
        return result;
    }
    HRESULT GetBufferSize(UINT32 *frames) {
        *frames = aligned;
        return S_OK;
    }
};
struct handle {
    fake_client *p = nullptr;
    void Reset() { p = nullptr; }
    fake_client *operator->() const { return p; }
};
int main() {
    capture_trial usb;
    for (double t : {17., 17.02, 17.04, 27., 27.02, 27.04, 37., 37.02, 37.04})
        usb.observe(t, 132000. / 44100, false);
    expect(usb.irregular > 2 && usb.batched(100000, 44100));
    expect(!usb.batched(50000, 44100));
    capture_trial regular;
    for (int i = 0; i < 35; i++)
        regular.observe(17 + i * 10., 10, false);
    expect(!regular.irregular && !regular.batched(100000, 44100));
    auto f = pcm_format{44100, 32, 24}.wave(false);
    expect(valid_bits(&f.Format) == 24 && f.Format.nBlockAlign == 8);
    for (HRESULT hr :
         {AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED, AUDCLNT_E_INVALID_DEVICE_PERIOD, AUDCLNT_E_UNSUPPORTED_FORMAT,
          AUDCLNT_E_DEVICE_IN_USE, AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED}) {
        fake_client clients[] = {{hr, 144}, {S_OK, 0}};
        int count = 0;
        handle c;
        auto result = open_exclusive(
            c,
            [&] {
                expect(!c.p && count < 2);
                return handle{&clients[count++]};
            },
            f.Format, 30000);
        if (period_error(hr))
            expect(count == 2 && result == S_OK &&
                   clients[1].span == (hr == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED ? 32653 : 30159));
        else
            expect(count == 1 && result == hr && format_error(hr) == (hr == AUDCLNT_E_UNSUPPORTED_FORMAT));
    }
    for (int bytes : {2, 3, 4}) {
        BYTE x[] = {0, 0, 0, 0};
        x[bytes - 1] = 0x80;
        expect(decode_pcm(x, bytes, bytes * 8) == -1);
        x[bytes - 1] = 0x40;
        expect(decode_pcm(x, bytes, bytes * 8) == .5f);
    }
    BYTE padded[] = {255, 0, 0, 0};
    expect(decode_pcm(padded, 4, 24) == 0 && decode_pcm(padded, 4, 32) > 0);
    for (auto f : {pcm_format{48000, 16, 16}, {48000, 24, 24}, {48000, 32, 24}, {48000, 32, 32}}) {
        auto wave = f.wave(false);
        stream stereo;
        stereo.fmt.w = static_cast<WAVEFORMATEX *>(CoTaskMemAlloc(sizeof wave));
        memcpy(stereo.fmt.w, &wave, sizeof wave);
        BYTE pair[8]{};
        stereo.encode(pair, frame{.5f, -.75f});
        auto decoded = stereo.decode(pair);
        expect(decoded.l == .5f && decoded.r == -.75f);
    }
    puts("exclusive alignment, HRESULT and PCM passed");
}
