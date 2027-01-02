#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

constexpr int input_rate = 44100;
constexpr unsigned packet_frames = 32;
struct packet {
    double arrival;
    uint64_t position;
    std::array<int32_t, packet_frames> left, right;
};

// One writer, one reader. The producer never waits for a renderer, even
// during output device replacement. The most recent 512 packets are retained.
struct capture_ring {
    struct slot {
        std::atomic<double> arrival;
        std::atomic<uint64_t> position;
        std::atomic<int32_t> left[packet_frames], right[packet_frames];
    };
    static_assert(std::atomic<double>::is_always_lock_free && std::atomic<uint64_t>::is_always_lock_free &&
                  std::atomic<int32_t>::is_always_lock_free);
    static constexpr unsigned capacity = 512;
    std::atomic<uint64_t> published{};
    std::atomic<bool> armed{};
    std::array<slot, capacity> slots;
    void publish(const int32_t *left, const int32_t *right, uint64_t pos, double t) {
        auto index = published.load(std::memory_order_relaxed);
        auto &s = slots[index % capacity];
        s.arrival.store(t, std::memory_order_release);
        s.position.store(pos, std::memory_order_release);
        for (unsigned i = 0; i < packet_frames; i++) {
            s.left[i].store(left[i], std::memory_order_release);
            s.right[i].store(right[i], std::memory_order_release);
        }
        published.store(index + 1, std::memory_order_release);
    }
    // The reader can be lapped while waiting for a render event. Check the
    // producer's latest QPC stamp without consuming or copying a packet.
    bool stalled(double now_ms, double started_ms) const {
        auto count = published.load(std::memory_order_acquire);
        double last =
            count ? slots[(count - 1) % capacity].arrival.load(std::memory_order_acquire) : started_ms;
        return now_ms - last > 1500 && published.load(std::memory_order_acquire) == count;
    }
    bool read(uint64_t index, packet &dest) const {
        auto count = published.load(std::memory_order_acquire);
        if (index >= count || count - index >= capacity)
            return false;
        const auto &s = slots[index % capacity];
        dest.arrival = s.arrival.load(std::memory_order_acquire);
        dest.position = s.position.load(std::memory_order_acquire);
        for (unsigned i = 0; i < packet_frames; i++) {
            dest.left[i] = s.left[i].load(std::memory_order_acquire);
            dest.right[i] = s.right[i].load(std::memory_order_acquire);
        }
        // The writer may already be filling slot published % capacity.
        return published.load(std::memory_order_acquire) - index < capacity;
    }
};
