#include "packets.hpp"
#include "sync.hpp"
#include <cstdlib>
#include <cstdio>
#include <thread>

static void expect(bool ok) {
    if (!ok)
        std::abort();
}
int main() {
    capture_ring r{};
    constexpr int K = 100000;
    auto fill = [&](int k) {
        int32_t x[packet_frames], y[packet_frames];
        for (unsigned j = 0; j < packet_frames; j++) {
            x[j] = k * packet_frames + j;
            y[j] = -x[j];
        }
        r.publish(x, y, k * packet_frames, k + .5);
    };
    for (unsigned i = 0; i < capture_ring::capacity; i++)
        fill(i);
    packet p;
    expect(!r.read(0, p) && r.read(1, p));
    std::thread writer([&] {
        for (unsigned k = r.capacity; k < K; k++)
            fill(k);
    });
    unsigned seen = 0;
    for (unsigned long long k = 1; k < K;) {
        auto n = r.published.load();
        if (k >= n) {
            std::this_thread::yield();
            continue;
        }
        if (!r.read(k, p)) {
            k = r.published.load() - 1;
            continue;
        }
        expect(p.arrival == k + .5 && p.position == k * packet_frames);
        for (unsigned j = 0; j < packet_frames; j++)
            expect(p.left[j] == int(k * packet_frames + j) && p.right[j] == -p.left[j]);
        ++seen;
        ++k;
    }
    writer.join();
    expect(seen > 0 && r.read(K - 1, p));
    clock_sync c;
    for (int i = 0; i < 1200; i++) {
        c.arrive(10. * i, 10000 + i * 10.);
        expect(c.correct(10, 0) == 0);
    }
    c.arrive(0, 25000);
    expect(c.edge == 25000 && c.warm == 1 && c.input.ppm == 0);
    puts("ASIO mailbox wrap, stereo, delayed reader and clock restart passed");
}
