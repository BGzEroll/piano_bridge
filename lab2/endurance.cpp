#include "test_audio.hpp"
#include "codes.hpp"
#include "sampler.hpp"
endpoint source;
wstring destination;
int duration=0;
#include "window.hpp"

int main(int argc,char**argv){
 if(argc!=3)return 2;
 apartment com;
 source=devices().at(atoi(argv[1]));destination=default_out();duration=atoi(argv[2]);
 if(!source.playback||source.id==destination||source.name.find(L"X41Q")==wstring::npos||duration<5)return 2;
 if(!SetThreadExecutionState(ES_CONTINUOUS|ES_DISPLAY_REQUIRED|ES_SYSTEM_REQUIRED))return 3;
 setbuf(stdout,nullptr);
 opts={2,125,.86,true};
 rec.start();
 std::atomic<bool> done{},primed{};
 std::thread sender([&]{try{pilot::run(source.id,destination,done,primed);}catch(HRESULT hr){rec.stop_reason=hr;}});
 while(!primed&&!rec.stop_reason)Sleep(10);
 int result=1;
 if(primed){
    std::thread stats([&]{
        while(!rec.tid&&!done)Sleep(5);
        sampler sample;sample.start(rec.tid);
        while(!done)Sleep(100);
    });
    window ui;result=ui.run();
    Sleep(200);done=true;stats.join();
 }
 done=true;sender.join();rec.finish();
 SetThreadExecutionState(ES_CONTINUOUS);
 printf("start=%.4f end=%.4f hr=%x loss=%u status=%d\n",rec.t0.load(),now(),rec.stop_reason.load(),rec.loss.load(),result);
 return result||rec.loss||rec.stop_reason;
}
