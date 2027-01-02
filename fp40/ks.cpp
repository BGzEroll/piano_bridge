#include "audio.hpp"
#include <ks.h>
#include <ksmedia.h>
#include <setupapi.h>
#include <cstdio>
struct handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    ~handle() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
};
DWORD io(HANDLE h, void *req, DWORD len, void *buf, DWORD bytes, DWORD *ret = nullptr) {
    OVERLAPPED ov{};
    event ready;
    ov.hEvent = ready.h;
    DWORD used{};
    if (!DeviceIoControl(h, IOCTL_KS_PROPERTY, req, len, buf, bytes, &used, &ov)) {
        DWORD e = GetLastError();
        if (e != ERROR_IO_PENDING)
            return e;
        if (!GetOverlappedResult(h, &ov, &used, TRUE))
            return GetLastError();
    }
    if (ret)
        *ret = used;
    return 0;
}
template <class T> DWORD prop(HANDLE h, GUID set, ULONG id, T &val, ULONG op = KSPROPERTY_TYPE_GET) {
    KSPROPERTY request{};
    request.Set = set;
    request.Id = id;
    request.Flags = op;
    return io(h, &request, sizeof request, &val, sizeof val);
}
template <class T> DWORD pin_prop(HANDLE h, ULONG i, ULONG id, T &val, DWORD *ret = nullptr) {
    KSP_PIN req{};
    req.Property.Set = KSPROPSETID_Pin;
    req.Property.Id = id;
    req.Property.Flags = KSPROPERTY_TYPE_GET;
    req.PinId = i;
    return io(h, &req, sizeof req, &val, sizeof val, ret);
}
using uint = unsigned;
struct wave_request {
    KSPROPERTY prop;
    void *addr;
    ULONG bytes, count;
};
struct wave_buffer {
    void *addr;
    ULONG bytes;
    BOOL barrier;
};
struct hw_latency {
    ULONG fifo, chip, codec;
};
struct reg_event {
    KSPROPERTY prop;
    HANDLE event;
};
DWORD state(HANDLE pin, KSSTATE target) {
    return prop(pin, KSPROPSETID_Connection, KSPROPERTY_CONNECTION_STATE, target, KSPROPERTY_TYPE_SET);
}
struct ks_runner {
    struct block {
        double t;
        int frames;
        uint64_t play, write;
        DWORD flags;
        double queue;
    };
    struct voice {
        OVERLAPPED ov{};
        event ready;
        KSSTREAM_HEADER head{};
        vector<BYTE> data;
    };
    vector<block> incoming;
    KSAUDIO_POSITION pos{};
    struct register_desc {
        void *address;
        ULONG bits;
        UINT64 numerator, denominator;
        ULONG accuracy;
    } position{};
    int frames;
    HANDLE pin;
    ks_runner(HANDLE p,int n) : frames(n),pin(p){}
    void consume(BYTE *src, int n, DWORD flags) {
        if (!n) return;
        auto t=now();
        prop(pin,KSPROPSETID_Audio,KSPROPERTY_AUDIO_POSITION,pos);
        float peak=0;
        for(int k=0;k<2*n;k++)peak=std::max(peak,fabsf(decode_pcm(src+k*3,3,24)));
        incoming.push_back({t,n,pos.PlayOffset,pos.WriteOffset,flags,peak});
    }
    void run(int seconds, wave_buffer b, DWORD regerr, HANDLE sig, int depth) {
        incoming.reserve(2000 * seconds);
        vector<voice> slots(depth);
        
        auto send = [&](voice &v) {
            v.ov = {};
            v.ov.hEvent = v.ready.h;
            v.head = {};
            v.head.Size = sizeof(KSSTREAM_HEADER);
            v.head.Data = v.data.data();
            v.head.FrameExtent = v.data.size();
            v.head.PresentationTime.Numerator = 1;
            v.head.PresentationTime.Denominator = 1;
            if (DeviceIoControl(pin, IOCTL_KS_READ_STREAM, nullptr, 0, &v.head, sizeof v.head, nullptr,
                                &v.ov))
                SetEvent(v.ready.h);
            else if (GetLastError() != ERROR_IO_PENDING) {
                printf(" read_error=%lu\n", GetLastError());
                return false;
            }
            return true;
        };
        priority pr;
        auto acquire = state(pin, KSSTATE_ACQUIRE);
        auto paused = state(pin, KSSTATE_PAUSE);
        int nwait = 1;
        if (b.addr) {
            frames = b.bytes / (12);
            ++nwait;
            struct request {
                KSPROPERTY prop;
                void *base;
            } r{};
            r.prop.Set = KSPROPSETID_RtAudio;
            r.prop.Id = 3;
            r.prop.Flags = KSPROPERTY_TYPE_GET;
            auto rc = io(pin, &r, sizeof r, &position, sizeof position);
            printf(" register_query=%lu width=%lu accuracy=%lu ratio=%llu/%llu\n", rc, position.bits,
                   position.accuracy, position.numerator, position.denominator);
            if (regerr)
                printf("polling register\n");
        } else
            for (auto &slot : slots) {
                slot.data.resize(frames * 6);
                ++nwait;
                if (!send(slot)) {
                    --nwait;
                    break;
                }
            }
        auto go = state(pin, KSSTATE_RUN);
        printf(" states=%lu/%lu/%lu block=%d depth=%d\n", acquire, paused, go, frames, depth);
        double start = now();
        unsigned cycle = 0;
        unsigned head = 0;
        while (nwait >= 2 && !go && now() - start < seconds * 1000) {
            HANDLE data_ready = b.addr ? sig : slots[head].ready.h;
            if (WaitForSingleObject(data_ready,500)!=WAIT_OBJECT_0)break;
            if (b.addr) {
                ULONG active = (++cycle) % 2;
                if (position.address && position.bits == 32) {
                    auto raw = *static_cast<volatile ULONG *>(position.address);
                    pos.WriteOffset = raw % b.bytes;
                    active = pos.WriteOffset >= b.bytes / 2;
                }
                if (b.barrier)
                    MemoryBarrier();
                consume((BYTE *)b.addr + (1 - active) * (b.bytes / 2), frames, 0);
            } else {
                auto &v = slots[head];
                DWORD used = 0;
                if (!GetOverlappedResult(pin, &v.ov, &used, FALSE)) {
                    printf(" completion_error=%lu\\n", GetLastError());
                    break;
                }
                consume(v.data.data(), v.head.DataUsed / (6), v.head.OptionsFlags);
                if (!send(v))
                    break;
                head = (head + 1) % (nwait - 1);
            }
        }
        state(pin, KSSTATE_PAUSE);
        state(pin, KSSTATE_STOP);
        if (!b.addr) {
            CancelIoEx(pin, nullptr);
            for (auto &v : slots)
                if (v.ov.hEvent) {
                    DWORD u;
                    GetOverlappedResult(pin, &v.ov, &u, TRUE);
                }
        }
        printf(" received=%zu elapsed=%.3f\n",incoming.size(),now()-start);
        auto file=fopen("ks.csv","w");
        for(auto z:incoming)fprintf(file,"%.6f,%d,%llu,%llu,%lu,%.8f\n",z.t,z.frames,z.play,z.write,z.flags,z.queue);
        fclose(file);
    }
};
int target_ms = 3, depth = 4;

void attempt(HANDLE h, uint i, WORD ch, int hz, bool loop, int seconds, bool ext, DWORD access) {
    struct connection {
        KSPIN_CONNECT connect;
        struct {
            KSDATAFORMAT DataFormat;
            WAVEFORMATEXTENSIBLE ext;
        } fmt;
    } req{};
    auto &c = req.connect;
    c.Interface.Set = KSINTERFACESETID_Standard;
    c.Interface.Id = loop ? KSINTERFACE_STANDARD_LOOPED_STREAMING : KSINTERFACE_STANDARD_STREAMING;
    c.Medium.Set = KSMEDIUMSETID_Standard;
    c.Medium.Id = KSMEDIUM_STANDARD_DEVIO;
    c.PinId = i;
    c.Priority.PriorityClass = KSPRIORITY_NORMAL;
    auto &fmt = req.fmt.DataFormat;
    fmt.FormatSize = sizeof(KSDATAFORMAT) + (ext ? 40 : 18);
    c.Priority.PrioritySubClass = 1;
    fmt.SampleSize = 6;
    fmt.MajorFormat = KSDATAFORMAT_TYPE_AUDIO;
    fmt.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
    fmt.Specifier = KSDATAFORMAT_SPECIFIER_WAVEFORMATEX;
    auto &ex = req.fmt.ext;
    ex.Format = {1, ch, DWORD(hz), DWORD(hz * 6), WORD(6), 24, 0};
    if (ext) {
        ex.Format.wFormatTag = 0xfffe;
        ex.Format.cbSize = 22;
        ex.dwChannelMask = ch == 1 ? 4 : 3;
        ex.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
        ex.Samples.wValidBitsPerSample = 24;
    }
    handle pin;
    auto rc = KsCreatePin(h, &c, access, &pin.h);
    printf(" ext=%d access=%lx", ext, access);
    printf(" open ch=%u Hz=%d loop=%d result=%lu", ch, hz, loop, rc);
    if (rc) {
        puts("");
        return;
    }
    auto p = pin.h;
    BOOL supported = FALSE;
    auto e = prop(p, KSPROPSETID_RtAudio, 8, supported);
    printf(" notify_query=%lu/%d", e, supported);
    hw_latency lat{};
    auto err = prop(p, KSPROPSETID_RtAudio, 2, lat);
    printf(" latency=%lu fifo=%lu chip=%lu codec=%lu", err, lat.fifo, lat.chip, lat.codec);
    KSAUDIO_POSITION pos{};
    printf(" pos_query=%lu", prop(p, KSPROPSETID_Audio, KSPROPERTY_AUDIO_POSITION, pos));
    wave_request r{};
    r.prop.Set = KSPROPSETID_RtAudio;
    r.prop.Id = 5;
    r.prop.Flags = KSPROPERTY_TYPE_GET;
    r.bytes = target_ms * 12;
    r.count = 2;
    wave_buffer b{};
    auto alloc = io(p, &r, sizeof r, &b, sizeof b);
    printf(" wave_event=%lu", alloc);
    if (alloc) {
        r.prop.Id = 1;
        alloc = io(p, &r, sizeof r, &b, sizeof b);
        printf(" wave_poll=%lu", alloc);
    }
    printf(" bytes=%lu\n", b.bytes);
    if (!seconds)
        return;
    if (loop && alloc)
        return;
    event signal;
    reg_event reg{};
    reg.prop.Set = KSPROPSETID_RtAudio;
    reg.prop.Id = 6;
    reg.prop.Flags = KSPROPERTY_TYPE_SET;
    reg.event = signal.h;
    auto regerr = loop ? io(p, &reg, sizeof reg, nullptr, 0) : 0;
    printf(" register=%lu\n", regerr);
    ks_runner runner(p, target_ms);
    runner.run(seconds, b, regerr, signal.h, depth);
    if (loop && !regerr) {
        reg.prop.Id = 7;
        io(p, &reg, sizeof reg, nullptr, 0);
    }
}
int main(int argc, char **argv) {
    apartment com;
    setbuf(stdout, nullptr);
    int filter = argc >= 3 ? atoi(argv[1]) : -1, pin = argc >= 3 ? atoi(argv[2]) : -1;
    auto devs =
        SetupDiGetClassDevsW(&KSCATEGORY_AUDIO, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    for (unsigned j = 0;; j++) {
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof iface;
        if (!SetupDiEnumDeviceInterfaces(devs, nullptr, &KSCATEGORY_AUDIO, j, &iface))
            break;
        SP_DEVINFO_DATA dev{};
        dev.cbSize = sizeof dev;
        DWORD n = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &iface, nullptr, 0, &n, nullptr);
        vector<BYTE> mem(n);
        auto detail = (SP_DEVICE_INTERFACE_DETAIL_DATA_W *)mem.data();
        detail->cbSize = sizeof *detail;
        if (!SetupDiGetDeviceInterfaceDetailW(devs, &iface, detail, n, nullptr, &dev))
            continue;
        wchar_t label[512]{};
        if (!SetupDiGetDeviceRegistryPropertyW(devs, &dev, SPDRP_FRIENDLYNAME, nullptr, (BYTE *)label,
                                               sizeof label, nullptr))
            SetupDiGetDeviceRegistryPropertyW(devs, &dev, SPDRP_DEVICEDESC, nullptr, (BYTE *)label,
                                              sizeof label, nullptr);
        wstring path=detail->DevicePath;
        if(path.find(L"vid_0582&pid_029c")==wstring::npos && path.find(L"VID_0582&PID_029C")==wstring::npos)continue;
        handle h{CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED,
                             nullptr)};
        printf("filter=%u name=%s ", j, utf8(label).c_str());
        if (h.h == INVALID_HANDLE_VALUE) {
            printf("open_error=%lu\n", GetLastError());
            continue;
        }
        ULONG count{};
        auto q = prop(h.h, KSPROPSETID_Pin, KSPROPERTY_PIN_CTYPES, count);
        printf("pins=%lu err=%lu\n", count, q);
        for (ULONG i = 0; i < count; ++i) {
            KSPIN_DATAFLOW flow{};
            KSPIN_COMMUNICATION comm{};
            KSPIN_CINSTANCES inst{};
            pin_prop(h.h, i, KSPROPERTY_PIN_DATAFLOW, flow);
            pin_prop(h.h, i, KSPROPERTY_PIN_COMMUNICATION, comm);
            pin_prop(h.h, i, KSPROPERTY_PIN_CINSTANCES, inst);
            printf(" pin=%lu flow=%d comm=%d instances=%lu/%lu", i, flow, comm, inst.CurrentCount,
                   inst.PossibleCount);
            alignas(8) BYTE data[16384]{};
            auto m = (KSMULTIPLE_ITEM *)data;
            DWORD size = 0;
            if (!pin_prop(h.h, i, KSPROPERTY_PIN_INTERFACES, data, &size)) {
                auto list = (KSPIN_INTERFACE *)(m + 1);
                for (ULONG k = 0; k < m->Count && sizeof(*m) + (k + 1) * sizeof(*list) <= size; k++)
                    printf(" if=%lu", list[k].Id);
            }
            bool pcm = false;
            if (!pin_prop(h.h, i, KSPROPERTY_PIN_DATARANGES, data, &size)) {
                ULONG off = sizeof(*m);
                for (ULONG k = 0; k < m->Count && off + sizeof(KSDATARANGE) <= size; k++) {
                    auto a = (KSDATARANGE_AUDIO *)(data + off);
                    auto bytes = a->DataRange.FormatSize;
                    if (bytes < sizeof(KSDATARANGE) || off + bytes > size)
                        break;
                    if (bytes >= sizeof(*a) && a->DataRange.MajorFormat == KSDATAFORMAT_TYPE_AUDIO) {
                        printf(" audio=%lu:%luch/%lu-%lu/%lu-%luHz", a->DataRange.SubFormat.Data1,
                               a->MaximumChannels, a->MinimumBitsPerSample, a->MaximumBitsPerSample,
                               a->MinimumSampleFrequency, a->MaximumSampleFrequency);
                        pcm |= a->DataRange.SubFormat == KSDATAFORMAT_SUBTYPE_PCM;
                    }
                    off += (bytes + 7) & ~7;
                }
            }
            puts("");
            if (int(j) == filter && int(i) == pin && flow == KSPIN_DATAFLOW_OUT &&
                comm != KSPIN_COMMUNICATION_BRIDGE && pcm && !inst.CurrentCount) {
                printf("sizes=%zu,%zu,%zu fmt=%lx,%lx,%lx\n", sizeof(KSPIN_CONNECT), sizeof(KSDATAFORMAT),
                       sizeof(WAVEFORMATEXTENSIBLE), KSDATAFORMAT_TYPE_AUDIO.Data1,
                       KSDATAFORMAT_SUBTYPE_PCM.Data1, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX.Data1);
                if (argc >= 7) {
                    target_ms = atoi(argv[5]);
                    depth = atoi(argv[6]);
                    if (depth < 1 || depth > 16 || target_ms < 1 || target_ms > 882)
                        return 2;
                    try {
                        attempt(h.h, i, 2, 44100, atoi(argv[4]), atoi(argv[3]),
                                argc<8 || atoi(argv[7]), GENERIC_READ | GENERIC_WRITE);
                    } catch (HRESULT hr) {
                        printf("hr=%08lx\n", hr);
                    }
                }
            }
        }
    }
    SetupDiDestroyDeviceInfoList(devs);
}
