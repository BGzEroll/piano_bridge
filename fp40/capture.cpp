#include "common.hpp"
struct row {double before,at,pos,qpc,n,flags,pad,clock,qclock,calls,peak;};
int main(int argc,char**argv){
 if(argc<4)return 2;
 try{
 apartment com;
 auto d=piano();
 auto f=pcm_format{44100,24,24}.wave(false);
 ComPtr<IAudioClient> c;
 event ready;
 int frames=atoi(argv[1]),ms=atoi(argv[2]),mode=atoi(argv[3]);
 auto span=(10000000LL*frames+22050)/44100;
 if(!frames)span=30000;
 if(mode==2){
 c=activate(d.id);
 check(c->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,0,span*3,span,&f.Format,nullptr));
 }else{
 check(open_exclusive(c,[&]{return activate(d.id);},f.Format,span));
 check(c->SetEventHandle(ready.h));}
 UINT32 size;check(c->GetBufferSize(&size));
 ComPtr<IAudioCaptureClient> reader;
 check(c->GetService(IID_PPV_ARGS(&reader)));
 ComPtr<IAudioClock> clock;UINT64 freq;
 check(c->GetService(IID_PPV_ARGS(&clock)));check(clock->GetFrequency(&freq));
 printf("frames=%d duration=%lld mode=%d size=%u freq=%llu\n",frames,span,mode,size,freq);
 vector<row> a;a.reserve(4*ms);
 timer wait;priority pr;
 if(mode==4)SetThreadAffinityMask(GetCurrentThread(),DWORD_PTR(1)<<6);
 double start=now(),cycles=cpu(GetCurrentThread()),next=start;
 check(c->Start());
 int calls=0;
 while(now()-start<ms){
 if(!mode||mode==4){if(WaitForSingleObject(ready.h,100)!=WAIT_OBJECT_0)break;}
 else if(mode==3){wait.sleep(next-now()-.15);while(now()<next)YieldProcessor();}
 else wait.sleep(.4);
 for(;;){
 BYTE *p;UINT32 n=0,pad=0;DWORD flags=0;UINT64 pos=0,stamp=0,u=0,v=0;
 double t=now();
 c->GetCurrentPadding(&pad);++calls;
 auto hr=reader->GetBuffer(&p,&n,&flags,&pos,&stamp);
 if(hr==AUDCLNT_S_BUFFER_EMPTY||hr==AUDCLNT_E_BUFFER_ERROR){if(mode==3)next=std::max(next,now()+.35);break;}
 check(hr);double at=now();
 clock->GetPosition(&u,&v);
 float peak=0;
 if(!(flags&AUDCLNT_BUFFERFLAGS_SILENT))for(unsigned i=0;i<n*2;i++)peak=std::max(peak,fabsf(decode_pcm(p+3*i,3,24)));
 check(reader->ReleaseBuffer(n));
 a.push_back({t,at,double(pos),stamp*.0001,double(n),double(flags),double(pad),u*1000./freq,v*.0001,double(calls),peak});
 next=at+frames/44.1-.23;
 }
 }
 check(c->Stop());
 printf("n=%zu cpu_ms=%.3f elapsed=%.4f polls=%d\n",a.size(),cpu(GetCurrentThread())-cycles,now()-start,calls);
 save("packets.bin",a);
 }catch(HRESULT hr){printf("fail=%08lx\n",hr);return 1;}
}
