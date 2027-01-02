#pragma once
#include "audio.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <psapi.h>
inline endpoint piano(){
    for(auto &d:devices())if(!d.playback&&d.name.find(L"Roland Digital Piano")!=wstring::npos)return d;
    throw E_INVALIDARG;
}
inline wstring headphones(){
    auto id=default_out();
    for(auto &d:devices())if(d.id==id&&d.name.find(L"SHINE")!=wstring::npos)return id;
    throw E_INVALIDARG;
}
struct timer {
    HANDLE h=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    ~timer(){CloseHandle(h);}
    void sleep(double ms){
        if(ms<=0)return;
        LARGE_INTEGER t;t.QuadPart=-LONGLONG(ms*10000+1);
        if(!SetWaitableTimer(h,&t,0,nullptr,nullptr,FALSE))throw E_FAIL;
        WaitForSingleObject(h,INFINITE);
    }
};
inline double cpu(HANDLE thread=nullptr){
 FILETIME a,b,k,u;
 if(thread)GetThreadTimes(thread,&a,&b,&k,&u);else GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u);
 auto value=[](FILETIME t){return (t.dwHighDateTime*4294967296.+t.dwLowDateTime)*1e-4;};
 return value(k)+value(u);
}
template<class T> void save(const char *name,const vector<T>& d){
 auto f=fopen(name,"wb");fwrite(d.data(),sizeof(T),d.size(),f);fclose(f);
}
