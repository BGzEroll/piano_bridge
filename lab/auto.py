"""Inject telemetry only into a build directory copy of the current candidate."""
from pathlib import Path
s=Path('src/audio.hpp').read_text()
def patch(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
patch('struct stream {','#include "events.hpp"\nstruct stream {')
patch('priority pr;', '''priority pr;
trace.worker=GetCurrentThreadId();trace.begin=now();trace.cpu=thread_ms();
trace.in_rate=in.rate();trace.out_rate=out.rate();trace.in_period=packet;trace.out_period=period;''')
patch('stats.samples += n;', '''trace.input.push_back({last_packet,stamp*.0001,position,stats.samples,n,flags,GetCurrentProcessorNumber()});
stats.samples+=n;''')
patch('double t = now();\n            drain();','double t=now();trace.wake.push_back({t,which,GetCurrentProcessorNumber()});drain();')
patch('cpu_wait = blocked;', 'cpu_wait=blocked;')
patch('blocked += now() - before_wait;', 'blocked+=now()-before_wait;trace.wake.push_back({now(),res+10,GetCurrentProcessorNumber()});')
patch('BYTE *buf;', 'double before=now(),fill=ring.frames();bool playing=ring.playing_now();BYTE *buf;')
patch('double expected = 0;', 'double released=now(),expected=0;')
patch('stats.stamps.written += n;', '''UINT64 pos=0,qpc=0;
 if(out.clock)out.clock->GetPosition(&pos,&qpc);
 trace.render.push_back({t,last_packet,before,released,now(),expected,fill,ring.frames(),ring.ppm,stats.backoff,offset,
 double(pos),qpc*.0001,stats.stamps.written,stats.samples,n,pad,ring.under,ring.over,stats.gap,stats.late,int(ok),int(playing),GetCurrentProcessorNumber()});
 trace.runtime=thread_ms(); trace.deadlines.push_back({ref,deadline,pressure,predicted});
 stats.stamps.written+=n;''')
patch('double ref = t;', 'double ref=t;if(opt.stall&&trace.render.size()&&trace.render.size()%opt.stall==0)Sleep(12);')
Path('build-lab/instrumented.hpp').write_text(s)

