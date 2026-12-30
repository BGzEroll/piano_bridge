#include "audio.hpp"

// Detect a quiet swept-frequency marker independently on two render loopbacks.
// Store only matched timestamps. No audio is written to disk.
constexpr int length = 480;
std::array<float, length> marker;
struct observer {
    stream s;
    ComPtr<IAudioCaptureClient> capture;
    std::array<float, 2 * length> samples{};
    int offset = 0;
    float z[4]{};
    vector<double> hits;
    double best = 0, when = 0;
    void open(const wstring &id) {
        s.client = activate(id);
        check(s.client->GetMixFormat(&s.fmt.w));
        check(s.client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                   AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 0, 0,
                                   s.fmt.w, nullptr));
        check(s.client->SetEventHandle(s.ready.h));
        if (s.rate() != 48000)
            throw HRESULT(E_INVALIDARG);
        check(s.client->GetService(IID_PPV_ARGS(&capture)));
        hits.reserve(1000);
        check(s.client->Start());
    }
    void read() {
        for (;;) {
            BYTE *p;
            UINT32 n;
            DWORD flags;
            UINT64 stamp;
            auto result = capture->GetBuffer(&p, &n, &flags, nullptr, &stamp);
            if (result == AUDCLNT_S_BUFFER_EMPTY)
                return;
            check(result);
            for (UINT i = 0; i < n; i++) {
                float v = flags & AUDCLNT_BUFFERFLAGS_SILENT ? 0 : s.decode(p + s.fmt.w->nBlockAlign * i).l;
                for (auto &prev : z) {
                    float next = v - prev;
                    prev = v;
                    v = next;
                }
                samples[offset] = samples[offset + length] = v;
                offset = (offset + 1) % length;
                if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR)
                    continue;
                double t = stamp * .0001 + (double(i) - length + 1) / 48;
                float dot = 0, energy = 0;
                for (int k = 0; k < length; k++) {
                    float a = samples[offset + k];
                    dot += a * marker[k];
                    energy += a * a;
                }
                if (best && t - when > 80) {
                    hits.push_back(when);
                    best = 0;
                }
                if (energy > 1e-10 && dot * dot > .06 * length * energy &&
                    dot * dot > best * length * energy) {
                    best = dot * dot / (length * energy);
                    when = t;
                }
            }
            check(capture->ReleaseBuffer(n));
        }
    }
};
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    apartment com;
    auto list = devices();
    auto id = unsigned(atoi(argv[1]));
    auto out = default_out();
    if (id >= list.size() || !list[id].playback || list[id].id == out)
        return 2;
    try {
        for (int i = 0; i < length; i++)
            marker[i] = sin(1.24 * i + .00085 * i * i);
        observer a, b;
        stream src;
        src.open_output(list[id].id);
        a.open(list[id].id);
        b.open(out);
        ComPtr<IAudioRenderClient> render;
        check(src.client->GetService(IID_PPV_ARGS(&render)));
        check(src.client->Start());
        HANDLE events[]{src.ready.h, a.s.ready.h, b.s.ready.h};
        unsigned sample = 0;
        double end = now() + 1000 * atoi(argv[2]);
        priority pr;
        while (now() < end) {
            auto e = WaitForMultipleObjects(3, events, FALSE, 1000);
            if (e == 1)
                a.read();
            else if (e == 2)
                b.read();
            else if (!e) {
                UINT32 pad;
                check(src.client->GetCurrentPadding(&pad));
                UINT n = src.size - pad;
                if (!n)
                    continue;
                BYTE *p;
                check(render->GetBuffer(n, &p));
                for (UINT i = 0; i < n; i++) {
                    int k = sample++ % 12000;
                    float v = k < length ? marker[k] * .00032f : 0;
                    src.encode(p + i * src.fmt.w->nBlockAlign, {v, v});
                }
                check(render->ReleaseBuffer(n, 0));
            }
        }
        distribution results;
        for (auto x : a.hits)
            for (auto y : b.hits)
                if (fabs(y - x) < 100)
                    results.add(y - x);
        printf("input=%u output=%u\n", unsigned(a.hits.size()), unsigned(b.hits.size()));
        results.print(stdout, "loopback_marker_delta");
        return !results.count;
    } catch (HRESULT e) {
        printf("hr=%lx\n", e);
        return 1;
    }
}
