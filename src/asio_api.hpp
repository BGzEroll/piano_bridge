#pragma once
#include "windows.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
// x64 COM slot declarations only. No vendor implementation or SDK in the tree.
namespace asio {
constexpr GUID cls = {0x232685c6, 0x6548, 0x49d8, {0x84, 0x6d, 0x41, 0x41, 0xa3, 0xef, 0x75, 0x60}};
constexpr GUID settings_id = {0xa26078c5, 0x2840, 0x4726, {0xb4, 0x27, 0xe6, 0x0f, 0xc8, 0xfe, 0xe4, 3}};
struct settings : IUnknown {
    virtual DWORD version() = 0;
    virtual void enumerate() = 0;
    virtual void callback(BOOL (*)(void *), void *) = 0;
    virtual long dev(long, long, void *, long) = 0;
    virtual long dev_set(long, long, void *, long) = 0;
    virtual long iface(long, long, long, void *, long) = 0;
    virtual long iface_set(long, long, long, void *, long) = 0;
    virtual long pin(long, long, long, long, void *, long) = 0;
    virtual long pin_set(long, long, long, long, void *, long) = 0;
};
#pragma pack(push, 4)
struct wide {
    uint32_t hi, lo;
    uint64_t number() const { return (uint64_t(hi) << 32) | lo; }
};
struct timeinfo;
struct channel {
    long id, input, active, group, type;
    char name[32];
};
struct buffers {
    long input, id;
    void *data[2];
};
struct callbacks {
    void (*flip)(long, long);
    void (*rate)(double);
    long (*message)(long, long, void *, double *);
    timeinfo *(*timed)(timeinfo *, long, long);
};
#pragma pack(pop)
struct driver : IUnknown {
    virtual long init(void *) = 0;
    virtual void name(char *) = 0;
    virtual long version() = 0;
    virtual void error(char *) = 0;
    virtual long start() = 0;
    virtual long stop() = 0;
    virtual long channels(long *, long *) = 0;
    virtual long latency(long *, long *) = 0;
    virtual long limits(long *, long *, long *, long *) = 0;
    virtual long accepts(double) = 0;
    virtual long rate(double *) = 0;
    virtual long set_rate(double) = 0;
    virtual long sources(void *, long *) = 0;
    virtual long select(long) = 0;
    virtual long position(wide *, wide *) = 0;
    virtual long info(channel *) = 0;
    virtual long create(buffers *, long, long, callbacks *) = 0;
    virtual long dispose() = 0;
    virtual long panel() = 0;
    virtual long future(long, void *) = 0;
    virtual long ready() = 0;
};
} // namespace asio
