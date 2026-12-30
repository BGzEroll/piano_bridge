#pragma once
#include "phase.hpp"
#include "resampler.hpp"

// Device position is in frames. QPC and arrival are in milliseconds.
struct audio_path {
    resampler ring;
    phase_control control;
    double predicted = 0, arrival = 0, stamp = 0;
    uint64_t expected = 0;
    double rate, anchor = 0, suspect = 0;
    bool pending = false;
    audio_path(unsigned in, unsigned out, unsigned packet, unsigned period)
        : ring(in, out), control(packet * 1000. / in, period * 1000. / out, ring.lookahead() * 1000. / in),
          rate(in) {}

    void reset() {
        ring.new_segment();
        control = phase_control(control.packet, control.period, control.fir);
        predicted = arrival = stamp = 0;
        pending = false;
    }
    bool arrive(uint64_t position, unsigned frames, double &qpc, double t, bool discontinuity,
                bool timestamp_error) {
        const double window = std::max(control.packet, control.period);
        // A flagged packet has no reliable clock pair. Preserve its samples
        // and check position continuity again on the next valid pair.
        if (timestamp_error) {
            qpc = 0;
            if (arrival)
                position = expected;
        }
        double pos = position * 1000. / rate;
        bool gap = arrival && (discontinuity || position != expected || t - arrival > 4 * window);
        // A single QPC outlier or a repeated quantized stamp is not a new
        // epoch. Require a second consistent point before changing bases.
        double offset = qpc - pos;
        if (!gap && qpc && stamp && std::abs(offset - anchor) > 2 * window) {
            gap = pending && std::abs(offset - suspect) <= window;
            suspect = offset;
            pending = true;
            if (!gap)
                qpc = 0;
        } else
            pending = false;
        if (gap)
            reset();
        if (qpc > stamp) {
            anchor = offset;
            stamp = qpc;
        } else
            qpc = 0;
        expected = position + frames;
        arrival = t;
        control.arrive(pos, qpc, t);
        return gap;
    }
};
