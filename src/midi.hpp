#pragma once
#include <memory>
#include "windows.hpp"
#include "stats.hpp"

struct midi_router {
    struct message {
        DWORD data, stamp;
        double time;
        MIDIHDR *sysex;
    };
    static constexpr unsigned capacity = 8192;
    std::array<message, capacity> queue{};
    std::atomic<unsigned> head{}, tail{}, lost{}, errors{}, count{};
    std::atomic<DWORD> last{}, timestamp{}, note{};
    std::atomic<int> sustain{}, keys{};
    std::atomic<double> elapsed{};
    distribution timing;
    struct destination {
        event wake;
        HMIDIOUT port{};
        std::thread thread;
    };
    std::unique_ptr<destination[]> outputs;
    unsigned targets = 0;
    std::array<std::atomic<unsigned>, capacity> remaining{};
    std::atomic<bool> stopping{};

    HMIDIIN input{};

    struct buffer {
        MIDIHDR hdr{};
        char data[16384];
    };
    buffer buffers[4];
    bool held[16][128]{};
    bool pedal[16]{};
    DWORD previous{};
    unsigned backwards{};

    static void CALLBACK receive(HMIDIIN, UINT type, DWORD_PTR instance, DWORD_PTR a, DWORD_PTR b) {
        auto &self = *reinterpret_cast<midi_router *>(instance);
        if (type == MIM_ERROR || type == MIM_LONGERROR)
            ++self.errors;
        bool long_msg = type == MIM_LONGDATA || type == MIM_LONGERROR;
        if (self.stopping || (!long_msg && type != MIM_DATA && type != MIM_MOREDATA))
            return;
        auto pos = self.head.load(std::memory_order_relaxed);
        if (pos - self.tail.load(std::memory_order_acquire) == capacity) {
            ++self.lost;
            return;
        }
        self.queue[pos % capacity] = {long_msg ? 0 : DWORD(a), DWORD(b), now(),
                                      long_msg ? reinterpret_cast<MIDIHDR *>(a) : nullptr};
        self.remaining[pos % capacity].store(self.targets, std::memory_order_relaxed);
        self.head.store(pos + 1, std::memory_order_release);
        for (unsigned i = 0; i < self.targets; i++)
            self.outputs[i].wake.signal();
    }
    void monitor(DWORD data) {
        DWORD op = data & 0xf0, k = (data >> 8) & 127, v = (data >> 16) & 127;
        if (op == 0x90 || op == 0x80) {
            bool on = op == 0x90 && v;
            auto &key = held[data & 15][k];
            keys += int(on) - int(key);
            key = on;
            note = data;
        }
        if (op == 0xb0 && k == 64) {
            sustain = v;
            pedal[data & 15] = v != 0;
        }
        last = data;
    }
    void dispatch(message m, HMIDIOUT out, unsigned pos) {
        if (m.sysex) {
            auto h = m.sysex;
            if (h->dwBytesRecorded) {
                if (out) {
                    MIDIHDR tx{};
                    tx.lpData = h->lpData;
                    tx.dwBufferLength = h->dwBytesRecorded;
                    if (midiOutPrepareHeader(out, &tx, sizeof tx))
                        ++errors;
                    else {
                        if (midiOutLongMsg(out, &tx, sizeof tx))
                            ++errors;
                        while (midiOutUnprepareHeader(out, &tx, sizeof tx) == MIDIERR_STILLPLAYING)
                            Sleep(1);
                    }
                }
            }
        } else if (out && midiOutShortMsg(out, m.data))
            ++errors;
        // Each worker consumes in order. The last destination retires each slot
        // and returns its SysEx buffer only after all ports are done reading.
        if (remaining[pos % capacity].fetch_sub(1, std::memory_order_acq_rel) != 1)
            return;
        if (auto h = m.sysex) {
            if (!stopping && midiInAddBuffer(input, h, sizeof *h))
                ++errors;
        } else {

            monitor(m.data);
        }
        double delay = now() - m.time;
        elapsed = delay;
        timing.add(delay);
        if (int32_t(m.stamp - previous) < 0)
            ++backwards;
        timestamp = previous = m.stamp;
        ++count;
        tail.store(pos + 1, std::memory_order_release);
    }
    void consume(destination &dest) {
        unsigned pos = 0;
        priority pr;
        for (;;) {
            WaitForSingleObject(dest.wake.h, INFINITE);

            while (pos != head.load(std::memory_order_acquire)) {
                dispatch(queue[pos % capacity], dest.port, pos);
                ++pos;
            }
            if (stopping)
                break;
        }
    }
    void start(UINT id, const vector<UINT> &dest) {
        auto verify = [](MMRESULT r) {
            if (r)
                throw r;
        };
        targets = std::max<unsigned>(1, dest.size());
        outputs = std::make_unique<destination[]>(targets);
        for (unsigned i = 0; i < dest.size(); i++)
            verify(midiOutOpen(&outputs[i].port, dest[i], 0, 0, 0));
        verify(
            midiInOpen(&input, id, DWORD_PTR(receive), DWORD_PTR(this), CALLBACK_FUNCTION | MIDI_IO_STATUS));
        for (auto &b : buffers) {
            b.hdr.lpData = b.data;
            b.hdr.dwBufferLength = sizeof b.data;
            verify(midiInPrepareHeader(input, &b.hdr, sizeof b.hdr));
            verify(midiInAddBuffer(input, &b.hdr, sizeof b.hdr));
        }
        now();
        for (unsigned i = 0; i < targets; i++)
            outputs[i].thread = std::thread([this, i] { consume(outputs[i]); });
        verify(midiInStart(input));
    }
    void finish() {
        if (input)
            midiInStop(input);
        stopping = true;
        for (unsigned i = 0; i < targets; i++)
            outputs[i].wake.signal();
        for (unsigned i = 0; i < targets; i++)
            if (outputs[i].thread.joinable())
                outputs[i].thread.join();
        if (input) {
            midiInReset(input);
            for (auto &b : buffers)
                midiInUnprepareHeader(input, &b.hdr, sizeof b.hdr);
            midiInClose(input);
            input = nullptr;
        }
        for (unsigned i = 0; i < targets; i++)
            if (auto out = outputs[i].port) {
                for (int ch = 0; ch < 16; ch++) {
                    if (pedal[ch])
                        midiOutShortMsg(out, 0x40b0 | ch);
                    for (int k = 0; k < 128; k++)
                        if (held[ch][k])
                            midiOutShortMsg(out, (k << 8) | 0x80 | ch);
                }
                midiOutClose(out);
            }
        targets = 0;
        outputs.reset();
    }
    ~midi_router() { finish(); }
    void report(FILE *log) {
        fprintf(log, "MIDI n=%u lost=%u errors=%u backwards=%u held=%d cc64=%d\n", count.load(), lost.load(),
                errors.load(), backwards, keys.load(), sustain.load());
        timing.print(log, "dispatch");
    }
};
