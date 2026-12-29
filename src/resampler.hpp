#pragma once
#include <vector>
#include <xmmintrin.h>
#include <cmath>
#include <algorithm>
#include <numbers>
#include <cstdint>

struct frame {
    float l, r;
};

// Both ring cursors belong to the same event thread. Hold the FIR history
// behind the read cursor, and reserve half a kernel of future samples.
class resampler {
    static constexpr int phases = 512;
    int half, taps;
    std::vector<float> table;
    std::vector<frame> ring;
    int mask;
    double input, output, target, nominal;
    int64_t write = 0, read = 0;
    double fraction = 0, filtered = 0, integral = 0;
    bool playing = false;

  public:
    int under = 0, over = 0;
    double ppm = 0;
    void reprime() {
        playing = false;
        filtered = 0;
    }
    bool playing_now() const { return playing; }
    bool short_block(int n) const { return playing && frames() < n * ratio() + half; }
    resampler(double in, double out, double reserve_ms)
        : half(2 * int(ceil(24 * std::max(1., in / out)))), taps(2 * half), table(taps * (phases + 1)),
          input(in), output(out), target(reserve_ms * .001 * in + half), nominal(in / out) {
        int size = 1;
        while (size < in * .25 + target + taps)
            size *= 2;
        mask = size - 1;
        ring.resize(size + taps);
        // Blackman-windowed fractional delay filters, normalized for unity DC.
        double cutoff = .955 * std::min(1., out / in);
        for (int p = 0; p <= phases; p++) {
            auto h = table.data() + p * taps;
            double sum = 0;
            for (int k = 0; k < taps; k++) {
                double x = k - half + 1 - double(p) / phases, t = std::numbers::pi * x;
                h[k] = (x == 0 ? cutoff : sin(t * cutoff) / t) *
                       (.42 + .5 * cos(t / half) + .08 * cos(2 * t / half));
                sum += h[k];
            }
            for (int k = 0; k < taps; k++)
                h[k] /= sum;
        }
    }
    int lookahead() const { return half; }
    // Once a confirmed source gap has already exhausted playout, do not
    // interpolate the pre-gap tail into the first block of a new segment.
    void new_segment() {
        reprime();
        integral = ppm = fraction = 0;
        write = read = 0;
        std::fill(ring.end() - taps - half, ring.end() - taps, frame{});
    }
    double frames() const { return write - read - fraction; }
    double queued_ms() const { return frames() * 1000 / input; }
    double ratio() const { return nominal * (1 + ppm * 1e-6); }
    template <class Source> void push(int n, Source get) {
        if (write - read + n + half > mask + 1) {
            ++over;
            read = write;
            fraction = 0;
            playing = false;
        }
        // Mirror only the prefix needed for contiguous convolution at wrap.
        for (int i = 0; i < n; i++) {
            auto index = write++ & mask;
            ring[index] = get(i);
            if (index < taps)
                ring[index + mask + 1] = ring[index];
        }
    }
    template <class Sink> bool pull(int n, double age_ms, double packet_ms, Sink put) {
        double needed = n * ratio();
        // Compensate the sawtooth in occupancy caused by discrete packet arrivals.
        double goal = target + (packet_ms - age_ms) * input * .001;
        if (!playing) {
            goal = std::max(goal, double(half));
            if (frames() < ceil(needed + goal))
                return false;
            read = write - int64_t(ceil(needed + goal));
            fraction = 0;
            playing = true;
            filtered = 0;
        }
        if (frames() < needed + half - 1) {
            playing = false;
            ++under;
            return false;
        }
        // Time-based gains: low-pass packet jitter before integrating clock error.
        double dt = n / output;
        double err = (frames() - needed - goal) / input;
        filtered += dt / (.65 + dt) * (err - filtered);
        integral = std::clamp(integral + filtered * dt * .055, -.003, .003);
        double next = std::clamp(integral + filtered * .48, -.005, .005) * 1e6;
        double step = ratio();
        for (int i = 0; i < n; i++) {
            double phase = fraction * phases;
            auto h = table.data() + int(phase) * taps;
            float alpha = phase - int(phase);
            int start = int((read - half + 1) & mask);
            __m128 a = _mm_setzero_ps(), b = a, z = _mm_set1_ps(alpha);
            for (int k = 0; k < taps; k += 4) {
                auto u = _mm_loadu_ps(h + k);
                auto v = _mm_loadu_ps(h + taps + k);
                auto w = _mm_add_ps(u, _mm_mul_ps(z, _mm_sub_ps(v, u)));
                a = _mm_add_ps(a, _mm_mul_ps(_mm_unpacklo_ps(w, w), _mm_loadu_ps(&ring[start + k].l)));
                b = _mm_add_ps(b, _mm_mul_ps(_mm_unpackhi_ps(w, w), _mm_loadu_ps(&ring[start + k + 2].l)));
            }
            a = _mm_add_ps(a, b);
            a = _mm_add_ps(a, _mm_movehl_ps(a, a));
            frame y{_mm_cvtss_f32(a), _mm_cvtss_f32(_mm_shuffle_ps(a, a, 1))};
            put(i, y);
            fraction += step;
            int advance = int(fraction);
            read += advance;
            fraction -= advance;
        }
        ppm = next;
        return true;
    }
};
