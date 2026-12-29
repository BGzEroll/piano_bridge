#pragma once
#include <random>
#include <immintrin.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <cstdio>
#include <atomic>
#include <thread>
#include <cstdint>
using std::vector;

// A unique, deterministic spread-spectrum burst every 100 ms. Both the
// reference and observed stream pass through the identical difference filter.
namespace pilot {
constexpr int length = 768, interval = 4800;
struct highpass {
    float z[3]{};
    float apply(float a) {
        for (float &prev : z) {
            auto next = a - prev;
            prev = a;
            a = next;
        }
        return a;
    }
};
struct code {
    float emit[length], ref[length];
    double submit = 0, play = 0;
    void init(unsigned id) {
        std::mt19937 gen(0xb730000 + id);
        highpass hp;
        double power = 0;
        for (int k = 0; k < length; k++) {
            float x = (gen() & 1 ? 1.f : -1.f) * std::min({1.f, k / 40.f, (length - 1 - k) / 40.f});
            emit[k] = x;
            ref[k] = hp.apply(x);
            power += ref[k] * ref[k];
        }
        for (auto &x : ref)
            x /= sqrt(power);
    }
};
struct hit {
    int id;
    double qpc, arrival;
    uint64_t pos;
    float score;
    unsigned flags;
};
struct packet {
    double arrival;
    uint64_t pos, qpc;
    unsigned n, flags;
};
struct detector {
    highpass filter;
    float samples[2 * length]{};
    int j = 0;
    hit pending{-1, 0, 0, 0, 0, 0};
    vector<hit> hits;
    vector<packet> packets;
    double energy = 0;
    void reserve(int s) {
        hits.reserve(100 * s);
        packets.reserve(500 * s);
    }
    void flush() {
        if (pending.id >= 0)
            hits.push_back(pending);
        pending.id = -1;
    }
    void sample(float v, double qpc, double now, uint64_t pos, unsigned flags, const vector<code> &codes,
                int latest) {
        float a = filter.apply(v);
        energy += double(a) * a - double(samples[j]) * samples[j];
        samples[j] = samples[j + length] = a;
        j = (j + 1) % length;
        if (pending.id >= 0 && pos > pending.pos + length - 1 + 72)
            flush();
        if (pos < length || energy < 1.e-10)
            return;
        for (int id = latest; id >= std::max(0, latest - 1); --id) {
            const float *p = codes[id].ref;
            __m128 r = _mm_setzero_ps();
            for (int k = 0; k < length; k += 4)
                r = _mm_add_ps(r, _mm_mul_ps(_mm_loadu_ps(samples + j + k), _mm_loadu_ps(p + k)));
            r = _mm_add_ps(r, _mm_movehl_ps(r, r));
            float dot = _mm_cvtss_f32(r) + _mm_cvtss_f32(_mm_shuffle_ps(r, r, 1));
            if (dot * dot < .085 * energy)
                continue;
            float score = dot / sqrt(energy);
            if (pending.id < 0 || fabsf(score) > fabsf(pending.score))
                pending = {id, qpc - (length - 1) / 48., now, pos - length + 1, score, flags};
        }
    }
    void drain(stream &s, IAudioCaptureClient *c, const vector<code> &codes, int latest) {
        for (;;) {
            BYTE *p;
            UINT32 n;
            DWORD flags;
            UINT64 stamp, pos;
            auto hr = c->GetBuffer(&p, &n, &flags, &pos, &stamp);
            if (hr == AUDCLNT_S_BUFFER_EMPTY)
                return;
            check(hr);
            double at = now();
            packets.push_back({at, pos, stamp, n, flags});
            for (unsigned i = 0; i < n; i++)
                sample(flags & AUDCLNT_BUFFERFLAGS_SILENT ? 0 : s.decode(p + i * s.fmt.w->nBlockAlign).l,
                       stamp * .0001 + i / 48., at, pos + i, flags, codes, latest);
            check(c->ReleaseBuffer(n));
        }
    }
    void save(const char *label) {
        flush();
        auto f = fopen((std::string(label) + ".csv").c_str(), "w");
        fprintf(f, "id,qpc,arrival,pos,score,flags\n");
        for (auto h : hits)
            fprintf(f, "%d,%.5f,%.5f,%llu,%.5f,%u\n", h.id, h.qpc, h.arrival, (unsigned long long)h.pos,
                    h.score, h.flags);
        fclose(f);
        f = fopen((std::string(label) + "_packets.csv").c_str(), "w");
        fprintf(f, "arrival,pos,qpc,n,flags\n");
        for (auto p : packets)
            fprintf(f, "%.5f,%llu,%.4f,%u,%u\n", p.arrival, (unsigned long long)p.pos, p.qpc * .0001, p.n,
                    p.flags);
        fclose(f);
    }
};
void run(const wstring &id, const wstring &dest, int seconds, int pause_ms = 0,
         audio_engine *engine = nullptr) {
    apartment com;
    stream src, a, b;
    src.open(id, false);
    a.open(id, true);
    b.open(dest, true);
    if (src.rate() != 48000 || b.rate() != 48000)
        throw HRESULT(E_INVALIDARG);
    ComPtr<IAudioRenderClient> feed;
    ComPtr<IAudioCaptureClient> ca, cb;
    check(src.client->GetService(IID_PPV_ARGS(&feed)));
    check(a.client->GetService(IID_PPV_ARGS(&ca)));
    check(b.client->GetService(IID_PPV_ARGS(&cb)));
    vector<code> codes(seconds * 10 + 100);
    for (unsigned i = 0; i < codes.size(); ++i)
        codes[i].init(i);
    detector da, db;
    da.reserve(seconds);
    db.reserve(seconds);
    UINT64 written = 0;
    int latest = -1;
    unsigned late = 0;
    auto generate = [&]() {
        UINT32 pad;
        check(src.client->GetCurrentPadding(&pad));
        if (written && !pad)
            ++late;
        UINT32 n = src.size - pad;
        if (!n)
            return;
        BYTE *p;
        check(feed->GetBuffer(n, &p));
        for (UINT i = 0; i < n; i++) {
            auto index = written + i;
            int k = index % interval;
            if (!k) {
                latest = int(index / interval);
                auto &mark = codes.at(latest);
                mark.submit = now();
                UINT64 pos, stamp;
                if (src.frequency && src.clock->GetPosition(&pos, &stamp) == S_OK && stamp)
                    mark.play = stamp * .0001 + index / 48. - 1000. * pos / src.frequency;
            }
            float x = k < length ? codes[latest].emit[k] * .00025f : 0.f;
            src.encode(p + i * src.fmt.w->nBlockAlign, {x, x});
        }
        written += n;
        check(feed->ReleaseBuffer(n, 0));
    };
    priority pr;
    generate();
    check(a.client->Start());
    check(b.client->Start());
    check(src.client->Start());
    double t = now(), halt = 0, resume = 0;
    HANDLE ev[] = {src.ready.h, a.ready.h, b.ready.h};
    while (now() - t < seconds * 1000) {
        if (pause_ms && !halt && now() - t > seconds * 400) {
            check(src.client->Stop());
            halt = now();
        }
        if (halt && !resume && now() - halt >= pause_ms) {
            check(src.client->Start());
            resume = now();
        }
        auto i = WaitForMultipleObjects(3, ev, FALSE, halt && !resume ? 1 : 1000);
        if (i == 0 && (!halt || resume))
            generate();
        if (i == 1)
            da.drain(a, ca.Get(), codes, latest);
        if (i == 2)
            db.drain(b, cb.Get(), codes, latest);
    }
    if (engine)
        engine->finish();
    printf("pilot_end=%.5f\n", now());
    src.client->Stop();
    a.client->Stop();
    b.client->Stop();
    da.save("source");
    db.save("sink");
    auto f = fopen("emit.csv", "w");
    fprintf(f, "id,submit,play\n");
    for (int i = 0; i <= latest; i++)
        fprintf(f, "%d,%.5f,%.5f\n", i, codes[i].submit, codes[i].play);
    fclose(f);
    printf("pilot t=%.4f halt=%.4f resume=%.4f codes=%d source=%zu sink=%zu empty=%u\n", t, halt, resume,
           latest + 1, da.hits.size(), db.hits.size(), late);
}
} // namespace pilot
