#include "test_audio.hpp"
#include "codes.hpp"
#include "sampler.hpp"
int main(int argc,char** argv){
 if(argc!=6)return 2;
 apartment com;
 auto d=devices().at(atoi(argv[1]));auto dest=default_out();
 int seconds=atoi(argv[2]);
 opts={atof(argv[3]),atof(argv[4]),atof(argv[5]),true};
 if(d.id==dest||seconds<1)return 2;
 setbuf(stdout,nullptr);
 printf("duration=%d mode=%.0f slew=%.0f amount=%.4f\n",seconds,opts.mode,opts.slew,opts.amount);
 rec.start(); std::atomic<bool> done=false,primed=false;
 std::thread signals;
 if(d.playback){
 signals=std::thread([&]{try{pilot::run(d.id,dest,done,primed);}catch(HRESULT hr){rec.stop_reason=hr;}});
 while(!primed&&!rec.stop_reason)Sleep(10);
 }
 auto audio=std::make_unique<audio_engine>(audio_config{d,dest,!d.playback});
 while(!rec.tid&&!audio->stats.error)Sleep(5);
 sampler sample;sample.start(rec.tid);
 double start=now();rec.t0=start;
 while(now()-start<seconds*1000.&&!rec.stop_reason&&!audio->stats.error)Sleep(50);
 audio->finish();
 if(audio->stats.error)rec.stop_reason=audio->stats.error.load();
 Sleep(150);done=true;
 if(signals.joinable())signals.join();
 rec.finish();
 auto f=fopen("report.txt","wb");audio->stats.report(f);fclose(f);
 printf("duration=%.3f hr=%lx pilot=%x under=%d over=%d gap=%d late=%d loss=%u\n",audio->stats.seconds,audio->stats.error.load(),rec.stop_reason.load(),audio->stats.under,audio->stats.over,audio->stats.gap,audio->stats.late,rec.loss.load());
 return rec.stop_reason||rec.loss;
}
