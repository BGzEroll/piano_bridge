#include "traced.hpp"
#include <cstdlib>
template<class T> void save(const char *name,const vector<T>& d){
 auto f=fopen(name,"wb");fwrite(d.data(),sizeof(T),d.size(),f);fclose(f);
}
int main(int argc,char **argv){
 if(argc!=7)return 2;
 apartment com;
 int ms=atoi(argv[1]);rec.packet=atoi(argv[2]);rec.delay=atof(argv[3]);rec.variant=atoi(argv[4]);rec.target=atof(argv[5]);rec.signal=atoi(argv[6]);
 rec.input.reserve(ms);rec.output.reserve(ms/2);
 if(rec.signal){rec.x.reserve(100*ms);rec.y.reserve(100*ms);}
 auto id=default_out();endpoint d{};bool sink=false;
 for(auto &e:devices()){
 if(!e.playback&&e.name.find(L"Roland Digital Piano")!=wstring::npos)d=e;
 if(e.playback&&id==e.id&&e.name.find(L"SHINE")!=wstring::npos)sink=true;}
 if(!sink||d.id.empty())return 3;
 double start=now(),base=used();
 audio_engine a({d,id,true});
 while(!a.stats.error&&now()-start<ms)Sleep(5);
 a.finish();double elapsed=now()-start;
 PROCESS_MEMORY_COUNTERS pm{};GetProcessMemoryInfo(GetCurrentProcess(),&pm,sizeof(pm));
 printf("elapsed=%.4f cpu=%.3f thread=%.3f peak_kb=%lu origin=%.5f launch=%.5f started=%.5f\n",elapsed,used()-base,rec.tcpu,DWORD(pm.PeakWorkingSetSize/1024),rec.first,rec.launch,rec.started);
 a.stats.report(stdout);
 save("in.bin",rec.input);save("out.bin",rec.output);
 if(rec.signal){save("input.f32",rec.x);save("output.f32",rec.y);}
 return a.stats.error||!a.stats.delay.count;
}
