#include "midi.hpp"
#include <cstdio>
#include <cstdlib>

int main() {
    midi_monitor m;
    auto send = [&](unsigned status, unsigned key = 0, unsigned value = 0) {
        DWORD packet = status | (key << 8) | (value << 16);
        m.accept(packet, m.messages + 1);
        if (m.last != packet || m.time != m.messages.load())
            std::abort();
    };
    auto expect = [&](int velocity, int pedal) {
        if (m.maximum() != velocity || m.pedal != pedal)
            std::abort();
    };
    send(0xb0, 64, 83);
    send(0x90, 60, 60);
    expect(60, 83);
    send(0x90, 64, 100);
    expect(100, 83);
    send(0x90, 67, 80);
    expect(100, 83);
    send(0x80, 64, 25);
    expect(80, 83);
    send(0x90, 60, 0);
    send(0x90, 67, 0);
    expect(0, 83);
    send(0x91, 60, 100);
    send(0x92, 60, 50);
    expect(100, 83);
    send(0xb1, 123);
    expect(50, 83);
    send(0xb2, 120);
    expect(0, 83);
    for (int i = 0; i <= 127; i++) {
        send(0xb0, 64, i);
        expect(0, i);
    }
    send(0x90, 21, 127);
    send(0xb0, 121);
    expect(127, 0);
    send(0xff);
    expect(0, 0);
    for (int k = 21; k <= 108; k++) {
        for (int i = 1; i <= 127; i++) {
            send(0x90, k, i);
            send(0x80, k, 64);
            if (m.keys[k] || m.strikes[k].exchange(0) != i)
                std::abort();
        }
    }
    send(0x90, 108, 90);
    send(0xb0, 64, 20);
    send(0xff);
    for (auto &v : m.strikes)
        if (v)
            std::abort();
    expect(0, 0);
    printf("passed %u messages\n", m.messages.load());
}
