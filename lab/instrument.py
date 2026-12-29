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
 const double advance=opt.advance<0?.55*std::min(period,packet):opt.advance;''')
patch('period * .72','period * opt.deadline')
patch('constexpr double reserve = 1.5;', 'double reserve=opt.reserve;')
patch('if (ring.under != stats.under || (waiting > period * .59 && t - last_pressure > 1000))','if (opt.adapt && (ring.under != stats.under || (waiting > period * .59 && t - last_pressure > 1000)))')
Path('build-lab/instrumented.hpp').write_text(s)

