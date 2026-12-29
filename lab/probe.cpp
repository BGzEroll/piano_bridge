#include "audio.hpp"
#include "pilot.hpp"
int main(int argc, char **argv) {
    if (argc != 4)
        return 2;
    apartment com;
    try {
        auto list = devices();
        auto d = list.at(atoi(argv[1]));
        auto sink = list.at(atoi(argv[2]));
        if (!d.playback || !sink.playback)
            return 2;
        pilot::run(d.id, sink.id, atoi(argv[3]));
    } catch (HRESULT hr) {
        printf("hr=%08lx\n", hr);
        return 1;
    }
}
