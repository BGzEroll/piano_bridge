#pragma once
#include "windows.hpp"
#include <array>

struct midi_monitor {
    HMIDIIN input{};
    std::atomic<unsigned> messages{}, errors{};
    std::atomic<DWORD> last{}, time{};
    std::array<std::atomic<uint8_t>, 128> keys{}, strikes{};
    std::atomic<uint8_t> pedal{};
    uint8_t held[16][128]{};
    ui_wake *wake{};

    void key_change(unsigned channel, unsigned key, uint8_t value) {
        held[channel][key] = value;
        uint8_t peak = 0;
        for (auto &row : held)
            peak = std::max(peak, row[key]);
        keys[key] = peak;
    }
    int maximum() const {
        int peak = 0;
        for (auto &key : keys)
            peak = std::max(peak, int(key.load(std::memory_order_relaxed)));
        return peak;
    }
    void accept(DWORD data, DWORD stamp) {
        unsigned op = data & 0xf0, ch = data & 15, key = (data >> 8) & 127, v = (data >> 16) & 127;
        bool changed = true;
        if (op == 0x80 || op == 0x90) {
            uint8_t down = op == 0x90 ? v : 0;
            key_change(ch, key, down);
            // A complete press/release may occur between two presents.
            if (down)
                strikes[key] = down;
        } else if ((data & 255) == 0xff) {
            for (auto &row : held)
                std::fill_n(row, 128, 0);
            for (int k = 0; k < 128; k++) {
                keys[k] = 0;
                strikes[k] = 0;
            }
            pedal = 0;
        } else if (op == 0xb0 && (key == 64 || key == 121)) {
            pedal = key == 64 ? v : 0;
        } else if (op == 0xb0 && (key == 120 || key == 123)) {
            for (unsigned k = 0; k < 128; k++) {
                key_change(ch, k, 0);
                if (!keys[k])
                    strikes[k] = 0;
            }
        } else
            changed = false;
        last = data;
        time = stamp;
        ++messages;
        if (changed && wake)
            wake->signal();
    }

    static void CALLBACK receive(HMIDIIN, UINT type, DWORD_PTR instance, DWORD_PTR data, DWORD_PTR stamp) {
        auto &self = *reinterpret_cast<midi_monitor *>(instance);
        if (type == MIM_DATA || type == MIM_MOREDATA)
            self.accept(DWORD(data), DWORD(stamp));
        if (type == MIM_ERROR)
            ++self.errors;
    }
    MMRESULT open(UINT id) {
        auto result =
            midiInOpen(&input, id, DWORD_PTR(receive), DWORD_PTR(this), CALLBACK_FUNCTION | MIDI_IO_STATUS);
        return result ? result : midiInStart(input);
    }
    ~midi_monitor() {
        if (input) {
            midiInStop(input);
            midiInClose(input);
        }
    }
};
