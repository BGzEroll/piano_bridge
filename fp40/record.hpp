#pragma once
#include "windows.hpp"
#include <array>
#include <cstdio>
#include <psapi.h>
struct lab {
 int packet=0,variant=0;
 double delay=-1,target=0;
 bool signal=false;
 vector<std::array<double,8>> input;
 vector<std::array<double,25>> output;
 vector<float> x,y;
 double first=0,launch=0,started=0,tcpu=0;
 void peak(vector<float>&dst,float l,float r){
 if(signal){dst.push_back(l);dst.push_back(r);}
 }
} rec;
inline double used(HANDLE h=nullptr){
 FILETIME a,b,k,u;
 if(h)GetThreadTimes(h,&a,&b,&k,&u);else GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u);
 auto value=[](FILETIME t){return (t.dwHighDateTime*4294967296.+t.dwLowDateTime)*1e-4;};
 return value(k)+value(u);
}
struct counter{double start=used(GetCurrentThread());~counter(){rec.tcpu=used(GetCurrentThread())-start;}};

