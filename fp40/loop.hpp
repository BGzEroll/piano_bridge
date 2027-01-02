#pragma once
#include "windows.hpp"
#include <array>
struct tap {
    static float code(unsigned id,unsigned j){
        unsigned x=1234567u+id*1447u+j*12309u;
        x^=x>>16;x*=0x45d9f3bu;x^=x>>16;x*=0x45d9f3bu;x^=x>>16;
        return (x&1)?.00025f:-.00025f;
    }
    struct block{unsigned id; double sent;};
    vector<block> marks;
    struct sample {double stamp;float v;};
    vector<sample> mix;
    std::atomic<bool> done{};
    std::thread worker;
    void start(){
        marks.reserve(300);
        worker=std::thread([this]{
          try{
          apartment com;
          auto client=activate(default_out());format f;check(client->GetMixFormat(&f.w));
          if(f.tag()!=3||f.w->nSamplesPerSec!=48000||f.w->nChannels!=2)return;
          check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,400000,0,f.w,nullptr));
          ComPtr<IAudioCaptureClient> cap;check(client->GetService(IID_PPV_ARGS(&cap)));
          mix.reserve(1200000);check(client->Start());
          while(!done){Sleep(3);for(;;){
            BYTE *p;UINT32 n;DWORD flags;UINT64 pos,q;
            auto hr=cap->GetBuffer(&p,&n,&flags,&pos,&q);if(hr==AUDCLNT_S_BUFFER_EMPTY)break;check(hr);
            for(unsigned i=0;i<n;i++)mix.push_back({q*.0001+i/48.,(flags & AUDCLNT_BUFFERFLAGS_SILENT)?0.f:((float*)p)[2*i]});
            check(cap->ReleaseBuffer(n));
          }}
          check(client->Stop());
          }catch(HRESULT h){printf("loopback=%08lx\n",h);}
        });
    }
    void finish(){
        Sleep(90);done=true;worker.join();
        auto f=fopen("hits.csv","w");
        for(auto [id,t]:marks){
            double best=0,stamp=0;
            auto it=std::lower_bound(mix.begin(),mix.end(),t-10,[](sample a,double b){return a.stamp<b;});
            for(;mix.end()-it>=480&&it->stamp<t+75;it++){
                double sum=0,energy=0;
                for(int k=0;k<480;k++){double v=it[k].v;sum+=code(id,k)*v;energy+=v*v;}
                double r=sum/(.00025*sqrt(480*energy+1e-30));
                if(r>best){best=r;stamp=it->stamp;}
            }
            fprintf(f,"%u,%.5f,%.5f,%.6f\n",id,t,stamp,best);
        }
        fclose(f);
    }
} detector;
