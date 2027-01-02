#include "packets.hpp"
#include "sync.hpp"
#include <cstdlib>
#include <cstdio>
#include <thread>
#include <new>

static void expect(bool ok) {
    if (!ok)
        std::abort();
}
static void capture_liveness() {
    capture_ring ring{};
    packet p;
    int32_t silence[packet_frames]{};
    constexpr double start = 10000;
    expect(!ring.stalled(start, start));
    expect(ring.stalled(start + 1501, start));

    // Simulate a two-second render wait without reading a single packet.
    constexpr unsigned count = 2 * input_rate / packet_frames;
    for (unsigned i = 0; i < count; ++i)
        ring.publish(silence, silence, i * packet_frames, start + i * packet_frames * 1000. / input_rate);
    expect(!ring.read(0, p));
    expect(!ring.stalled(start + 2000, start));

    // After discarding the backlog, the next packet must be readable.
    auto cursor = ring.published.load();
    ring.publish(silence, silence, cursor * packet_frames, start + 2001);
    expect(ring.read(cursor, p) && p.position == cursor * packet_frames);
    expect(!ring.stalled(start + 3501, start));
    expect(ring.stalled(start + 3502, start));

    // The next host constructs a fresh ring in the same shared mapping.
    new (&ring) capture_ring{};
    constexpr double restart = start + 4000;
    expect(!ring.read(0, p) && !ring.stalled(restart, restart));
    ring.publish(silence, silence, 0, restart + 10);
    expect(ring.read(0, p) && p.position == 0 && !ring.stalled(restart + 20, restart));
}

int main() {
    capture_liveness();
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
