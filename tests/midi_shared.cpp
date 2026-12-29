#include "windows.hpp"
#include <cstdio>
struct listener {
    HMIDIIN port{};
    unsigned count = 0, errors = 0;
    uint64_t digest = 0;
    static void CALLBACK receive(HMIDIIN, UINT type, DWORD_PTR context, DWORD_PTR data, DWORD_PTR) {
        auto &l = *(listener *)context;
        if (type == MIM_ERROR)
            ++l.errors;
        if (type == MIM_DATA || type == MIM_MOREDATA) {
            ++l.count;
            l.digest = l.digest * 31 + DWORD(data);
        }
    }
    MMRESULT open(UINT id) {
        auto r =
            midiInOpen(&port, id, DWORD_PTR(receive), DWORD_PTR(this), CALLBACK_FUNCTION | MIDI_IO_STATUS);
        return r ? r : midiInStart(port);
    }
    void close() {
        if (port) {
            midiInStop(port);
            midiInReset(port);
            midiInClose(port);
            port = nullptr;
        }
    }
    ~listener() { close(); }
};
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    listener a, b;
    auto id = atoi(argv[1]);
    auto x = a.open(id), y = b.open(id);
    printf("open/start=%u,%u\n", x, y);
    fflush(stdout);
    if (x || y)
        return 1;
    Sleep(1000 * atoi(argv[2]));
    a.close();
    b.close();
    bool match = a.digest == b.digest && a.count == b.count;
    printf("count=%u,%u errors=%u,%u match=%s\n", a.count, b.count, a.errors, b.errors,
           a.count ? (match ? "yes" : "no") : "unobserved");
    return !match || a.errors || b.errors;
}
