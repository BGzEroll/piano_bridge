#include "common.hpp"
void probe(const wstring &id,bool output){
 auto c=activate(id);format m;check(c->GetMixFormat(&m.w));REFERENCE_TIME def,min;
 check(c->GetDevicePeriod(&def,&min));
 printf("endpoint=%s mix=%s period=%lld min=%lld\n",output?"SHINE":"Roland",utf8(m.label()).c_str(),def,min);
 for(unsigned rate:{8000,11025,16000,22050,24000,32000,44100,48000,88200,96000,176400,192000,352800,384000}){
 for(int ch:{1,2,4,6,8})for(int b:{16,24,32,33,34})for(int plain=0;plain<2;plain++){
 if(plain&&b==33)continue;
 WORD bits=std::min(b,32);
 auto f=pcm_format{rate,bits,WORD(b==33?24:bits)}.wave(plain);
 auto &w=f.Format;w.nChannels=ch;w.nBlockAlign=bits/8*ch;w.nAvgBytesPerSec=rate*w.nBlockAlign;
 f.dwChannelMask=ch==1?4:ch==2?3:ch==4?51:ch==6?63:1599;
 if(b==34){f.SubFormat.Data1=3;if(plain)w.wFormatTag=3;}
 format closest;
 auto hr=c->IsFormatSupported(output?AUDCLNT_SHAREMODE_SHARED:AUDCLNT_SHAREMODE_EXCLUSIVE,&w,output?&closest.w:nullptr);
 if(hr==S_OK)printf("exact %u ch=%d valid=%u bits=%d float=%d plain=%d\n",rate,ch,valid_bits(&w),bits,b==34,plain);
 }}
}
void run(int mode,int req,int duration,double late){
 auto c=activate(headphones());
 ComPtr<IAudioClient3> a;check(c.As(&a));
 AudioClientProperties p{};p.cbSize=sizeof(p);p.eCategory=mode==2?AudioCategory_GameEffects:mode==3?AUDIO_STREAM_CATEGORY(10):AudioCategory_Media;
 p.Options=AUDCLNT_STREAMOPTIONS(mode==1?1:mode==4?2:0);
 auto hr=a->SetClientProperties(&p);printf("mode=%d req=%d props=%08lx ",mode,req,hr);check(hr);
 format f;check(a->GetMixFormat(&f.w));
 auto w=f.w;UINT32 def,step,lo,hi,cur,size;
 check(a->GetSharedModeEnginePeriod(w,&def,&step,&lo,&hi));
 printf("rate=%lu mix=%s default=%u step=%u min=%u max=%u ",w->nSamplesPerSec,utf8(f.label()).c_str(),def,step,lo,hi);
 if(mode==5)check(c->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,req,0,w,nullptr));
 else check(a->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK,req?req:lo,w,nullptr));
 event ev;check(c->SetEventHandle(ev.h));format actual;check(a->GetCurrentSharedModeEnginePeriod(&actual.w,&cur));check(c->GetBufferSize(&size));
 REFERENCE_TIME latency;check(c->GetStreamLatency(&latency));
 printf("actual=%u size=%u latency=%lld\n",cur,size,latency);
 if(!duration)return;
 ComPtr<IAudioClock> clock;UINT64 freq;
 check(c->GetService(IID_PPV_ARGS(&clock)));check(clock->GetFrequency(&freq));
 ComPtr<IAudioRenderClient> render;check(c->GetService(IID_PPV_ARGS(&render)));
 vector<std::array<double,10>> rows;rows.reserve(duration);
 auto send=[&](UINT32 n){BYTE *buf;check(render->GetBuffer(n,&buf));check(render->ReleaseBuffer(n,AUDCLNT_BUFFERFLAGS_SILENT));};
 unsigned written=size;send(size);priority pr;timer wait;check(c->Start());double start=now();
 while(now()-start<duration){
 if(WaitForSingleObject(ev.h,300)!=0)break;
 double t=now();UINT32 pad,after;check(c->GetCurrentPadding(&pad));
 UINT64 pos=0,stamp=0;clock->GetPosition(&pos,&stamp);
 double predicted=stamp*.0001+(written/double(w->nSamplesPerSec)-pos/double(freq))*1000;
 if(pad>=cur)continue;
 if(late>0)wait.sleep(late);
 check(c->GetCurrentPadding(&after));double at=now();send(cur-pad);
 double end=now();UINT32 post;check(c->GetCurrentPadding(&post));
 rows.push_back({t,at,end,stamp*.0001,pos*1000./freq,predicted,double(written),double(pad),double(after),double(post)});
 written+=cur-pad;
 }
 check(c->Stop());save("render.bin",rows);
}
int main(int argc,char **argv){
 apartment com;
 try{if(argc==1){probe(piano().id,false);probe(headphones(),true);
 for(int m:{0,1,2,3,4,5})for(int n:{0,48,96,144,192,240,480}){
 try{run(m,m==5?n*100:n,0,0);}catch(HRESULT hr){printf("error=%08lx\n",hr);}
 }
 }else run(atoi(argv[1]),atoi(argv[2]),atoi(argv[3]),atof(argv[4]));
 }catch(HRESULT hr){printf("error=%08lx\n",hr);return 1;}
}
