#pragma once
#include "windows.hpp"
#include <psapi.h>
#include <array>
#include <memory>
namespace measurement {
using namespace std;
// One producer per series, a separate low-priority writer owns every file.
template<size_t N,int Size=8192>struct logpipe{
 using row=array<double,N>;
 const char* name;
 vector<row> data=vector<row>(Size);
 atomic<uint64_t> put{},read{},lost{};
 FILE* f=nullptr;
 logpipe(const char* name):name(name){}
 void push_back(row rec){
    auto i=put.load(memory_order_relaxed);
    if(i-read.load(memory_order_acquire)==Size){++lost;return;}
    data[i%Size]=rec;
    put.store(i+1,memory_order_release);
 }
 void save(){
    if(!f){f=fopen(name,"wb");if(!f)abort();}
    auto r=read.load(memory_order_relaxed),n=put.load(memory_order_acquire);
    while(n>r){
        auto len=min(n-r,Size-r%Size);
        if(fwrite(&data[r%Size],sizeof(row),len,f)!=len)abort();
        r+=len;
    }
    fflush(f);
    read.store(r,memory_order_release);
 }
 void close(){save();fclose(f);}
};
struct capture{double t;UINT64 position,stamp;UINT32 frames;DWORD flags;};
struct telemetry{
 logpipe<7,32768> packets{"packets.bin"};
 logpipe<3,32768> wake{"wake.bin"};
 logpipe<37,16384> output{"blocks.bin"};
 logpipe<5> src{"src.bin"},dst{"dst.bin"};
 logpipe<6> source_hits{"source_hits.bin"},sink_hits{"sink_hits.bin"};
 logpipe<6> post_hits{"post_hits.bin"};
 struct tap{double expected;uint64_t pos;unsigned n;float data[2048];};
 vector<tap> transient=vector<tap>(256);
 atomic<uint64_t> produce{},consume{},tap_loss{};
 tap* begin_block(unsigned n){
    if(!opts_record||n>2048)return nullptr;
    if(produce-consume>=transient.size()){++tap_loss;return nullptr;}
    auto& v=transient[produce%transient.size()];v.n=n;return &v;
 }
 bool opts_record=false;
 logpipe<4> emit{"emit.bin"};
 logpipe<2> ui{"frames.bin"};
 atomic<double> t0{};
 atomic<DWORD> tid{};
 atomic<bool> quit{};
 atomic<unsigned> loss{};
 atomic<int> stop_reason{},stage{};
 thread writer;
 void start(){
    writer=thread([&]{
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    auto fp=fopen("health.csv","w");
    fprintf(fp,"qpc,cpu_ms,thread_ms,handles,rss,private,peak,packets,blocks,emitted,src_hits,dst_hits,dropped,stage,ui,hr\n");
    HANDLE worker=nullptr;
    auto cpu=[](HANDLE thread){
        FILETIME a{},b{},u{},k{};
        if(thread)GetThreadTimes(thread,&a,&b,&k,&u);else GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u);
        return (k.dwHighDateTime*4294967296.+k.dwLowDateTime+u.dwHighDateTime*4294967296.+u.dwLowDateTime)/1e4;
    };
    for(;;){
        bool last=quit.load();
        if(!worker&&tid)worker=OpenThread(THREAD_QUERY_LIMITED_INFORMATION,FALSE,tid);
        auto proc=GetCurrentProcess();PROCESS_MEMORY_COUNTERS_EX pm{};DWORD count=0;GetProcessHandleCount(proc,&count);
        GetProcessMemoryInfo(proc,(PROCESS_MEMORY_COUNTERS*)&pm,sizeof pm);
        auto write=[&](auto& pipe){if(last)pipe.close();else pipe.save();};
        write(packets);write(wake);write(output);write(src);write(dst);write(source_hits);write(sink_hits);write(post_hits);write(emit);write(ui);
        loss=tap_loss+post_hits.lost+packets.lost+wake.lost+output.lost+src.lost+dst.lost+source_hits.lost+sink_hits.lost+emit.lost+ui.lost;
        fprintf(fp,"%.5f,%.4f,%.4f,%lu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%u,%d,%llu,%d\n",now(),cpu(nullptr),worker?cpu(worker):0,count,pm.WorkingSetSize,pm.PrivateUsage,pm.PeakWorkingSetSize,packets.put.load(),output.put.load(),emit.put.load(),source_hits.put.load(),sink_hits.put.load(),loss.load(),stage.load(),ui.put.load(),stop_reason.load());
        fflush(fp);if(last)break;
        Sleep(1000);
    }
    if(worker)CloseHandle(worker);
    fclose(fp);
    });
 }
 void finish(){quit=true;writer.join();}
} rec;
struct config{double mode=2,slew=160,amount=.86;bool fixture=false;} opts;
}
using measurement::rec;
using measurement::opts;
