#pragma once
#include <memory>
// Test-only MTA capture pump. The consumer retains its slot until ReleaseBuffer.
struct split_capture {
    struct packet {
        double at;
        UINT64 pos, stamp;
        DWORD flags;
        UINT n;
    };
    std::array<packet, 32> ring{};
    vector<BYTE> bytes;
    unsigned stride;
    std::atomic<unsigned> head{}, tail{};
    std::atomic<HRESULT> error{};
    std::atomic<unsigned> lost{};
    std::thread thread;
    event stop, notified;
    vector<std::pair<double, double>> transit;
    double cpu = 0;
    void start(stream &in) {
        stride = in.size * in.fmt.w->nBlockAlign;
        bytes.resize(stride * ring.size());
        transit.reserve(100000);
        thread = std::thread([&, this] {
            try {
                apartment com;
                ComPtr<IAudioCaptureClient> reader;
                check(in.client->GetService(IID_PPV_ARGS(&reader)));
                priority pr;
                HANDLE ev[] = {stop.h, in.ready.h};
                auto begin = thread_ms();
                while (WaitForMultipleObjects(2, ev, FALSE, 2000) == 1) {
                    for (;;) {
                        BYTE *p;
                        packet b;
                        auto hr = reader->GetBuffer(&p, &b.n, &b.flags, &b.pos, &b.stamp);
                        if (hr == AUDCLNT_S_BUFFER_EMPTY)
                            break;
                        check(hr);
                        b.at = now();
                        auto j = head.load(std::memory_order_relaxed);
                        if (j - tail.load() == ring.size())
                            ++lost;
                        else {
                            auto id = j % ring.size();
                            ring[id] = b;
                            if (!(b.flags & AUDCLNT_BUFFERFLAGS_SILENT))
                                memcpy(bytes.data() + id * stride, p, b.n * in.fmt.w->nBlockAlign);
                            head.store(j + 1, std::memory_order_release);
                            notified.signal();
                        }
                        check(reader->ReleaseBuffer(b.n));
                    }
                }
                cpu = thread_ms() - begin;
            } catch (HRESULT hr) {
                error = hr;
                notified.signal();
            }
        });
    }
    HRESULT GetBuffer(BYTE **p, UINT32 *n, DWORD *flags, UINT64 *pos, UINT64 *stamp) {
        if (auto hr = error.load(); FAILED(hr))
            return hr;
        auto j = tail.load(std::memory_order_relaxed);
        if (j == head.load(std::memory_order_acquire))
            return AUDCLNT_S_BUFFER_EMPTY;
        auto id = j % ring.size();
        auto b = ring[id];
        *p = bytes.data() + id * stride;
        *n = b.n;
        *flags = b.flags;
        *pos = b.pos;
        *stamp = b.stamp;
        transit.emplace_back(b.at, now());
        return S_OK;
    }
    HRESULT ReleaseBuffer(UINT) {
        ++tail;
        return S_OK;
    }
    void finish() {
        stop.signal();
        if (thread.joinable())
            thread.join();
    }
    ~split_capture() {
        finish();
        printf("producer_ms=%.3f lost=%u\n", cpu, lost.load());
        FILE *f = fopen("split.csv", "w");
        fprintf(f, "acquire,consume\n");
        for (auto [a, b] : transit)
            fprintf(f, "%.5f,%.5f\n", a, b);
        fclose(f);
    }
};
