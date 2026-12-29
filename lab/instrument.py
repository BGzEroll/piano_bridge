"""Build a test-only copy from the immutable v0.3.0 engine. No release tracing."""
import subprocess
from pathlib import Path
s=subprocess.check_output(['git','show','v0.3.0:src/audio.hpp']).decode()
def patch(before,after):
 global s
 assert s.count(before)==1,before
 s=s.replace(before,after)
patch('struct stream {','#include "events.hpp"\nstruct stream {')
patch('priority pr;', '''priority pr;
if(opt.no_mmcss&&pr.task){AvRevertMmThreadCharacteristics(pr.task);pr.task=nullptr;}
trace.worker=GetCurrentThreadId();
trace.begin=now();trace.cpu=thread_ms();''')
patch('stats.samples += n;', '''trace.input.push_back({last_packet,stamp*.0001,position,stats.samples,n,flags,GetCurrentProcessorNumber()});
stats.samples += n;''')
patch('double t = now();','''double t=now();
trace.wake.push_back({t,which,GetCurrentProcessorNumber()});''')
patch('DWORD res = WaitForMultipleObjects(feed ? 4 : 3, pending, FALSE, INFINITE);','''DWORD res=WaitForMultipleObjects(feed?4:3,pending,FALSE,INFINITE);
 trace.wake.push_back({now(),res+10,GetCurrentProcessorNumber()});''')
patch('BYTE *buf;', '''double before=now(),fill=ring.frames();
 bool playing=ring.playing_now();
 BYTE *buf;''')
patch('if (ok)\n                stats.stamps.submit','''double released=now();
 if(ok)stats.stamps.submit''')
patch('stats.stamps.written += n;', '''UINT64 pos=0,qpc=0;
 if(out.clock)out.clock->GetPosition(&pos,&qpc);
 double expected=out.frequency? qpc*.0001+out.ms(stats.stamps.written)-pos*1000./out.frequency:0;
 trace.render.push_back({t,last_packet,before,released,now(),expected,fill,ring.frames(),ring.ppm,stats.backoff,offset,
 double(pos),qpc*.0001,stats.stamps.written,stats.samples,n,pad,ring.under,ring.over,stats.gap,stats.late,int(ok),int(playing),GetCurrentProcessorNumber()});
 stats.stamps.written+=n;
 trace.runtime=thread_ms();''')
patch('const double advance = timer.h ? .55 * std::min(period, packet) : 0;',
'''trace.in_rate=in.rate();trace.out_rate=out.rate();trace.in_period=packet;trace.out_period=period;
 double advance=opt.advance<0?.55*std::min(period,packet):opt.advance;''')
patch('period * .72','period * opt.deadline')
patch('constexpr double reserve = 1.5;', 'double reserve=opt.reserve;')
patch('if (ring.under != stats.under || (waiting > period * .59 && t - last_pressure > 1000))','if (opt.adapt && (ring.under != stats.under || (waiting > period * .59 && t - last_pressure > 1000)))')
patch("in.open(cfg.in.id, cfg.in.playback);",'''if(!cfg.in.playback&&opt.exclusive){
    auto test=activate(cfg.in.id); WAVEFORMATEX pcm={1,1,48000,96000,2,16,0};
    auto dur=opt.exclusive*10LL;
    auto hr=test->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,dur,dur,&pcm,nullptr);
    trace.init_hr=hr;
    if(SUCCEEDED(hr)){
        in.client=test;
        in.fmt.w=(WAVEFORMATEX*)CoTaskMemAlloc(sizeof pcm);
        *in.fmt.w=pcm;
        check(in.client->SetEventHandle(in.ready.h));
        check(in.client->GetBufferSize(&in.size));in.period=in.size;
        in.client->GetStreamLatency(&in.latency);
        if(SUCCEEDED(in.client->GetService(IID_PPV_ARGS(&in.clock))))in.clock->GetFrequency(&in.frequency);
    }
}
if(!in.client)in.open(cfg.in.id,cfg.in.playback);''')
patch("double last_pressure = 0;",'''double last_pressure=0;
 double predicted=0;
 double pressure=0;bool selected_phase=false;''')
patch('double offset = advance - stats.backoff;', '''double offset=advance-stats.backoff;
 double ref=t;
 if(opt.policy&&predicted>0){
 double err=t-predicted;
 if(fabs(err)<.45*period){
 ref=predicted;
 pressure=std::max(pressure*.998,std::max(0.,err-.3));
 }
 }
 double limit_time=ref+period*opt.deadline;
 if(opt.policy==2){
 limit_time-=std::min(pressure,.18*period);
 if(pressure>period*.1&&t-last_pressure>1500){
 stats.backoff=std::min(advance,stats.backoff+.5);last_pressure=t;
 }
 }
 if(opt.policy==4)ref=t;
 // Experimental equal-period fast path: lock the playout target to a
 // single phase observation. No repeated sample skipping or reopening.
 if(opt.policy>=6&&!selected_phase&&last_packet&&fabs(period-packet)<.01){
    double eta=packet-(ref-last_packet);
    if(eta>0&&eta<period*(opt.policy==6?.70:.86)){
        advance=packet+eta+reserve-(opt.policy==6?1.6:.6);
        offset=advance;
    }
    selected_phase=true;
 }
 if(opt.policy>=6&&ring.under){advance=opt.advance;offset=std::max(0.,advance-stats.backoff);}
 ''')
patch('t + period * opt.deadline - now()', 'limit_time - now()')
patch('t - last_packet + offset, in.ms(in.period)','ref-last_packet+offset, in.ms(in.period)')
patch('t - last_packet + offset > packet', 'ref - last_packet + offset > packet')
patch('stats.stamps.written+=n;', '''if(qpc&&out.frequency){
 // At zero padding the next shared engine pull is roughly one period
 // before this frame's stream position. Reject discontinuous clock epochs.
 double model=expected-period;
 predicted=fabs(model-(t+period))<period*.4 ? model:0;
 }
 stats.stamps.written+=n;''')
patch('feed ? 4 : 3, events', 'opt.policy==3?2:(feed ? 4 : 3), events')
patch('if (opt.adapt && (ring.under', 'if(opt.adapt && (ring.under')
patch('waiting > period * .59', 'waiting > period * (opt.policy?.80:.59)')
patch('trace.runtime=thread_ms();', 'trace.runtime=thread_ms(); trace.deadlines.push_back({ref,limit_time,pressure,predicted});')
patch('double ref=t;', '''double ref=t;
 if(opt.stall&&trace.render.size()>0&&trace.render.size()%opt.stall==0)Sleep(12);''')
Path('build-lab/instrumented.hpp').write_text(s)

