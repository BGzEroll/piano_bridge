#pragma once
#include "stats.hpp"

struct timing {
    struct packet {
        uint64_t begin, position, qpc;
        double arrival;
    };
    std::array<packet, 128> history{};
    unsigned packets = 0;
    uint64_t written = 0;
    unsigned breaks = 0, invalid = 0;
    distribution input_age, residence, render_lead, device;
    void push(uint64_t frames, UINT64 pos, UINT64 qpc, double arrival, DWORD flags) {
        if (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) {
            qpc = 0;
            ++invalid;
        }
        if (packets) {
            auto &prev = history[(packets - 1) % history.size()];
            if (pos != prev.position + frames - prev.begin) {
                ++breaks;
                packets = 0;
            }
        }
        history[packets++ % history.size()] = {frames, pos, qpc, arrival};
        if (qpc)
            input_age.add(arrival - qpc * .0001);
    }
    double submit(double first, double rate, double t, IAudioClock *clock, UINT64 freq, UINT32 output_rate) {
        for (unsigned i = 0; i < std::min<size_t>(packets, history.size()); i++) {
            auto &p = history[(packets - i - 1) % history.size()];
            if (first < p.begin)
                continue;
            residence.add(t - p.arrival);
            UINT64 pos, stamp;
            if (p.qpc && freq && clock->GetPosition(&pos, &stamp) == S_OK) {
                double captured = p.qpc * .0001 + (first - p.begin) * 1000 / rate;
                double played = stamp * .0001 + (double(written) / output_rate - double(pos) / freq) * 1000;
                render_lead.add(played - t);
                device.add(played - captured);
                return played;
            }
            break;
        }
        return 0;
    }
    void print(FILE *f) {
        fprintf(f, "position_breaks=%u timestamp_errors=%u\n", breaks, invalid);
        input_age.print(f, "capture_first_age");
        residence.print(f, "first_frame_residence");
        render_lead.print(f, "render_clock_lead");
        device.print(f, "stream_clock_delta");
    }
};
