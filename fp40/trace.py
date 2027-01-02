from pathlib import Path
import sys
src=Path(sys.argv[1])
s=(src/'audio.hpp').read_text()
def replace(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
replace('#include "capture.hpp"','#include "record.hpp"\n#include "capture.hpp"')
replace('f.Format, minimum);','f.Format, rec.packet?(10000000LL*rec.packet+22050)/44100:minimum);')
replace('return validate(stop, normal);','return rec.packet ? true : validate(stop, normal);')
replace('                stats.samples += n;', '''                rec.input.push_back({t,stamp*.0001,double(position),double(stats.samples),double(n),double(flags),control.input.epoch,control.input_rate.ppm});
                stats.samples += n;''')
replace('                    peaks.l =', '                    rec.peak(rec.x,x.l,x.r);\n                    peaks.l =')
replace('        priority pr;', '''        counter measure;priority pr;
        if(rec.variant==4)SetThreadAffinityMask(GetCurrentThread(),1ull<<6);
        if(rec.variant==5)AvSetMmThreadPriority(pr.task,AVRT_PRIORITY_CRITICAL);''')
replace('        check(in.client->Start());','''        if(rec.delay<0){rec.launch=now();check(in.client->Start());rec.started=now();}''')
replace('        check(out.client->Start());','''        check(out.client->Start());
        if(rec.delay>=0){
          if(WaitForSingleObject(out.ready.h,200)!=0)throw E_FAIL;
          rec.first=now();
          UINT32 pad;check(out.client->GetCurrentPadding(&pad));
          if(pad<out.period){
             check(render->GetBuffer(out.period-pad,&initial));
             check(render->ReleaseBuffer(out.period-pad,AUDCLNT_BUFFERFLAGS_SILENT)); written+=out.period-pad;
          }
          LARGE_INTEGER due;due.QuadPart=-LONGLONG(1+rec.delay*10000);
          SetWaitableTimer(timer.h,&due,0,nullptr,nullptr,FALSE);WaitForSingleObject(timer.h,100);
          rec.launch=now();check(in.client->Start());rec.started=now();
        }''')
replace('            double deadline = control.deadline;', '''            if(rec.variant && path.arrival)control.target=rec.target;
            double deadline = control.deadline;''')
replace('            BYTE *buf;', '            double begin=now();BYTE *buf;')
replace('                out.encode(', '                rec.peak(rec.y,x.l,x.r);out.encode(')
replace('            double expected = ok ? out.playout(written) : 0;', '            double release=now();double expected = ok ? out.playout(written) : 0;')
replace('                stats.work.add(cost);','''                stats.work.add(cost);
            rec.output.push_back({t,path.arrival,begin,release,expected,fill_at_restart,ring.frames(),ring.ppm,double(written-n),double(stats.samples),double(n),double(pad),double(ok),double(restart),double(stats.resyncs),control.ref,deadline,control.guard,control.input.epoch,control.feed,control.target,cost,control.input_rate.ppm,control.output_rate.ppm,double(GetCurrentProcessorNumber())});''')
Path('build/traced.hpp').write_text(s)

