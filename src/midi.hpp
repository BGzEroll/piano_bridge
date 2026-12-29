#pragma once
#include "windows.hpp"
#include <array>

struct midi_monitor {
    HMIDIIN input{};
    std::atomic<unsigned> messages{}, errors{};
    std::atomic<DWORD> last{}, time{};
    std::array<std::atomic<uint8_t>, 128> keys{};
    std::atomic<uint8_t> velocity{}, pedal{};
    uint8_t held[16][128]{};

    void accept(DWORD data, DWORD stamp) {
        unsigned op = data & 0xf0, ch = data & 15, key = (data >> 8) & 127, v = (data >> 16) & 127;
        if (op == 0x80 || op == 0x90) {
            held[ch][key] = op == 0x90 ? v : 0;
            uint8_t peak = 0;
            for (auto &channel : held)
                peak = std::max(peak, channel[key]);
            keys[key] = peak;
            if (op == 0x90 && v)
                velocity = v;
        } else if (op == 0xb0) {
            if (key == 64)
                pedal = v;
            if (key == 123 || key == 120) {
                for (unsigned k = 0; k < 128; k++) {
                    held[ch][k] = 0;
                    uint8_t peak = 0;
                    for (auto &channel : held)
                        peak = std::max(peak, channel[k]);
                    keys[k] = peak;
                }
            }
        }
        last = data;
        time = stamp;
        ++messages;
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
