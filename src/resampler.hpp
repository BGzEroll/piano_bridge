#pragma once
#include <vector>
#include <immintrin.h>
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
    static constexpr int phases = 640;
    int half, taps;
    std::vector<float> table;
    std::vector<frame> ring;
    int mask;
    double input, nominal;
    int64_t write = 0, read = 0;
    double fraction = 0;
    bool playing = false;
    bool rational = false;
    // At 44.1 -> 48 kHz each 160 outputs advance exactly 147 inputs.
    // The subtable is visited in output order. No phase interpolation or
    // accumulated floating-point phase error on a complete rational block.
    __attribute__((target("avx2,fma"))) frame convolve(int start, const float *h) const {
        __m256 a = _mm256_setzero_ps(), b = a, c = a, d = a;
        const auto dup = _mm256_setr_epi32(0, 0, 1, 1, 2, 2, 3, 3);
        auto w = [&](const float *ptr) __attribute__((target("avx2,fma"))) {
            return _mm256_permutevar8x32_ps(_mm256_castps128_ps256(_mm_loadu_ps(ptr)), dup);
        };
        for (int k = 0; k < 128; k += 16) {
            a = _mm256_fmadd_ps(w(h + k), _mm256_loadu_ps(&ring[start + k].l), a);
            b = _mm256_fmadd_ps(w(h + k + 4), _mm256_loadu_ps(&ring[start + k + 4].l), b);
            c = _mm256_fmadd_ps(w(h + k + 8), _mm256_loadu_ps(&ring[start + k + 8].l), c);
            d = _mm256_fmadd_ps(w(h + k + 12), _mm256_loadu_ps(&ring[start + k + 12].l), d);
        }
        a = _mm256_add_ps(_mm256_add_ps(a, b), _mm256_add_ps(c, d));
        auto pair = _mm_add_ps(_mm256_castps256_ps128(a), _mm256_extractf128_ps(a, 1));
        pair = _mm_add_ps(pair, _mm_movehl_ps(pair, pair));
        return {_mm_cvtss_f32(pair), _mm_cvtss_f32(_mm_shuffle_ps(pair, pair, 1))};
    }

  public:
    int under = 0, over = 0;
    double ppm = 0;
    bool playing_now() const { return playing; }
    bool short_block(int n) const { return playing && frames() < n * ratio() + half; }
    resampler(double in, double out)
        : half(2 * int(ceil(32 * std::max(1., in / out)))), taps(2 * half), table(taps * (phases + 1)),
          input(in), nominal(in / out) {
        rational = in == 44100 && out == 48000 && taps == 128 && __builtin_cpu_supports("avx2") &&
                   __builtin_cpu_supports("fma");
        int size = 1;
        while (size < in * .25 + taps)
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
    // Clear FIR history before the first sample of a new segment.
    void new_segment() {
        playing = false;
        ppm = fraction = 0;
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
    template <class Sink> bool pull(int n, double prefill_ms, double next, Sink put) {
        double step = ratio(), needed = n * step;
        if (!playing) {
            double want = std::ceil(std::max(prefill_ms * input * .001, needed + half));
            if (frames() < want)
                return false;
            read = write - int64_t(want);
            fraction = 0;
            playing = true;
        }
        // The last convolution must end strictly before the write cursor.
        if (frames() <= (n - 1) * step + half) {
            playing = false;
            ++under;
            return false;
        }
        if (rational && !ppm && !fraction && n % 160 == 0) {
            for (int i = 0; i < n; i++) {
                int u = i * 147;
                put(i, convolve(int((read + u / 160 - half + 1) & mask),
                                table.data() + (u % 160) * (phases / 160) * taps));
            }
            read += n / 160 * 147;
            ppm = next;
            return true;
        }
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
