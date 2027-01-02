#include "source.hpp"
#include "audio.hpp"
#include "midi.hpp"
#include <random>
// Input-only comparison. No render client. Stats and diagnostic audio stay in
// RAM until the stream is stopped, and only automated takes may be exported.
struct stimulus {
    HMIDIOUT port{};
    midi_monitor watch;
    std::vector<std::array<double, 4>> log;
    void open() {
        auto names = midi_names();
        auto i = std::find(names.begin(), names.end(), L"Roland Digital Piano");
        if (i == names.end() || watch.open(i - names.begin()))
            throw E_FAIL;
        for (unsigned k = 0; k < midiOutGetNumDevs(); k++) {
            MIDIOUTCAPSW info{};
            midiOutGetDevCapsW(k, &info, sizeof info);
            if (wstring(info.szPname) == L"Roland Digital Piano" &&
                !midiOutOpen(&port, k, 0, 0, CALLBACK_NULL))
                return;
        }
        throw E_FAIL;
    }
    ~stimulus() {
        if (port) {
            midiOutShortMsg(port, 0x3c80);
            midiOutShortMsg(port, 0x40b0);
            midiOutClose(port);
        }
    }
    void run(int seed) {
        std::mt19937 rng(seed);
        for (int k = 0; k < 8 && !watch.messages; k++) {
            Sleep(561 + rng() % 179);
            int v = k % 2 ? 29 : 19;
            double start = now();
            if (midiOutShortMsg(port, 0x3c90 | (v << 16)))
                break;
            double sent = now();
            Sleep(122);
            midiOutShortMsg(port, 0x3c80);
            log.push_back({start, sent, now(), double(v)});
        }
        Sleep(850);
    }
};
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    setbuf(stdout, nullptr);
    try {
        asio::profile com;
        asio::source rec;
        int block = atoi(argv[1]), seed = atoi(argv[2]);
        if (!seed) {
            rec.open(block);
            return 0;
        }
        if (block)
            rec.prepare(block, 12500, 16);
        else {
            rec.block = 441;
            rec.rows.resize(2000);
            rec.pcm.resize(441 * 2000);
        }
        stimulus notes;
        notes.open();
        double start = now(), cost = asio::cpu();
        std::atomic<bool> done{};
        std::thread playing;
        auto begin = [&] {
            playing = std::thread([&] {
                notes.run(seed);
                done = true;
            });
        };
        try {
            if (block) {
                rec.start();
                asio::pump(550);
                if (!rec.count)
                    throw E_FAIL;
                begin();
                while (!done)
                    asio::pump(40);
                rec.stop();
            } else {
                stream in;
                event stop;
                wstring label;
                for (auto &e : devices())
                    if (!e.playback && e.name.find(L"Roland Digital Piano") != wstring::npos) {
                        in.open_input(e, stop.h, label);
                        break;
                    }
                if (!in.client || in.size != 441)
                    throw E_FAIL;
                ComPtr<IAudioCaptureClient> cap;
                check(in.client->GetService(IID_PPV_ARGS(&cap)));
                priority pr;
                rec.launch = now();
                check(in.client->Start());
                rec.returned = now();
                begin();
                while (!done) {
                    if (WaitForSingleObject(in.ready.h, 500) != 0)
                        throw E_FAIL;
                    BYTE *p;
                    UINT32 n;
                    DWORD flags;
                    UINT64 pos, stamp;
                    auto hr = cap->GetBuffer(&p, &n, &flags, &pos, &stamp);
                    if (hr == AUDCLNT_S_BUFFER_EMPTY)
                        continue;
                    check(hr);
                    double t = now();
                    auto k = rec.count.load();
                    if (n != 441 || k >= rec.rows.size())
                        throw E_FAIL;
                    for (int j = 0; j < 441; j++)
                        rec.pcm[441 * k + j] =
                            flags & AUDCLNT_BUFFERFLAGS_SILENT ? frame{} : in.decode(p + 6 * j);
                    check(cap->ReleaseBuffer(n));
                    rec.rows[k] = {t,  now(),         double(k % 2), double(k * 441), -1,
                                   -1, double(flags), double(pos),   stamp * .0001};
                    ++rec.count;
                }
                in.client->Stop();
            }
        } catch (...) {
            if (playing.joinable())
                playing.join();
            throw;
        }
        playing.join();
        printf("elapsed=%.6f cpu_ms=%.6f external=%u\n", now() - start, asio::cpu() - cost,
               notes.watch.messages.load());
        rec.write(!notes.watch.messages && notes.log.size() == 8);
        asio::save("notes.bin", notes.log, notes.log.size());
        return rec.faults || rec.xruns || notes.watch.messages || notes.log.size() != 8;
    } catch (HRESULT h) {
        printf("error=%08lx\n", h);
        return 1;
    }
}
