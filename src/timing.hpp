#pragma once
#include "stats.hpp"

struct timing {
    struct packet {
        uint64_t begin;
        double stamp, arrival;
    };
    std::array<packet, 128> history{};
    unsigned packets = 0, invalid = 0;
    distribution input_age, residence, render_lead, device;
    void push(uint64_t begin, double stamp, double arrival) {
        history[packets++ % history.size()] = {begin, stamp, arrival};
        if (stamp)
            input_age.add(arrival - stamp);
        else
            ++invalid;
    }
    void submit(double first, double rate, double t, double played) {
        for (unsigned i = 0; i < std::min<size_t>(packets, history.size()); i++) {
            auto &p = history[(packets - i - 1) % history.size()];
            if (first < p.begin)
                continue;
            residence.add(t - p.arrival);
            if (played) {
                render_lead.add(played - t);
                if (p.stamp)
                    device.add(played - p.stamp - (first - p.begin) * 1000 / rate);
            }
            break;
        }
    }
    void print(FILE *f) {
        fprintf(f, "invalid_capture_timestamps=%u\n", invalid);
        input_age.print(f, "capture_first_age");
        residence.print(f, "first_frame_residence");
        render_lead.print(f, "render_clock_lead");
        device.print(f, "stream_clock_delta");
    }
};
