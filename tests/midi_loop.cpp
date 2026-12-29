#include "midi.hpp"
#include <cstdio>

// Use three user-selected virtual cables with identically named input/output ends.
constexpr int total = 24000;
struct receiver {
    std::array<DWORD, total> data{};
    std::array<double, total> time{};
    std::atomic<unsigned> count{};
    HMIDIIN handle{};
    static void CALLBACK capture(HMIDIIN, UINT type, DWORD_PTR ctx, DWORD_PTR msg, DWORD_PTR) {
        if (type != MIM_DATA && type != MIM_MOREDATA)
            return;
        auto &r = *(receiver *)ctx;
        auto i = r.count.load();
        if (i < total) {
            r.time[i] = now();
            r.data[i] = DWORD(msg);
        }
        ++r.count;
    }
    void open(UINT id) {
        if (midiInOpen(&handle, id, DWORD_PTR(capture), DWORD_PTR(this), CALLBACK_FUNCTION) ||
            midiInStart(handle))
            throw 1;
    }
    ~receiver() {
        if (handle) {
            midiInStop(handle);
            midiInClose(handle);
        }
    }
};
static UINT port(bool output, const wstring &name) {
    auto names = midi_names(output);
    auto it = std::find(names.begin(), names.end(), name);
    if (it == names.end())
        throw 1;
    return UINT(it - names.begin());
}
int wmain(int argc, wchar_t **argv) {
    if (argc != 4 || wstring(argv[1]) == argv[2] || wstring(argv[2]) == argv[3] ||
        wstring(argv[1]) == argv[3]) {
        puts("Usage: midi_loop.exe <virtual source> <virtual target A> <virtual target B>");
        return 2;
    }
    try {
        auto targets = std::make_unique<receiver[]>(2);
        for (int i = 0; i < 2; i++)
            targets[i].open(port(false, argv[i + 2]));
        midi_router r;
        r.start(port(false, argv[1]), {port(true, argv[2]), port(true, argv[3])});
        HMIDIOUT sender;
        if (midiOutOpen(&sender, port(true, argv[1]), 0, 0, 0))
            throw 1;
        auto expected = std::make_unique<receiver>();
        for (int i = 0; i < total; i++) {
            int step = i % 12, group = i / 12, key = 40 + group % 32 + step % 4;
            DWORD msg;
            if (step < 4)
                msg = 0x90 | (key << 8) | ((group % 127 + 1) << 16);
            else if (step < 8)
                msg = (step % 2 ? 0x90 : 0x80) | (key << 8);
            else
                msg = 0xb0 | ((56 + step) << 8) | ((group % 128) << 16);
            expected->data[i] = msg;
            expected->time[i] = now();
            if (midiOutShortMsg(sender, msg))
                throw 1;
            if (step == 11)
                Sleep(4);
        }
        midiOutClose(sender);
        for (int wait = 0; wait < 200 && (targets[0].count < total || targets[1].count < total); wait++)
            Sleep(10);
        bool bad = r.errors || r.lost;
        for (int i = 0; i < 2; i++) {
            auto &dst = targets[i];
            distribution duration;
            int mismatch = 0;
            auto count = dst.count.load();
            for (unsigned j = 0; j < std::min<unsigned>(count, total); j++) {
                if (dst.data[j] != expected->data[j])
                    ++mismatch;
                duration.add(dst.time[j] - expected->time[j]);
            }
            printf("target=%d received=%u mismatch=%d\n", i, count, mismatch);
            duration.print(stdout, "roundtrip");
            bad |= count != total || mismatch;
        }
        r.finish();
        r.report(stdout);
        return bad || r.backwards || r.count != total || r.keys || r.sustain != (total / 12 - 1) % 128;
    } catch (...) {
        puts("Could not use the three named virtual cables");
        return 1;
    }
}
