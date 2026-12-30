from pathlib import Path
d=Path('build-cycle')
s=Path("src/audio.hpp").read_text().replace('constexpr WORD channels=2;', 'WORD channels=opts.fixture?1:2;').replace('f.dwChannelMask=3;', 'f.dwChannelMask=opts.fixture?4:3;')
def change(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
change('#include "windows.hpp"','#include "record.hpp"')
change('in.open_input(cfg.in);','''if(cfg.in.playback&&opts.fixture)in.open(cfg.in.id,true);
else if(opts.fixture&&cfg.in.name.find(L"SHINE")!=wstring::npos){
 if(!in.try_capture(cfg.in,48000,16,16,30000))throw HRESULT(AUDCLNT_E_UNSUPPORTED_FORMAT);
}else in.open_input(cfg.in);''')
change('phase_control control(packet,period,in.ms(ring.lookahead()));','''phase_control control(packet,period,in.ms(ring.lookahead()));
control.mode=opts.mode;control.slew=opts.slew;control.amount=opts.amount;rec.tid=GetCurrentThreadId();''')
change('predicted=0;in.fit={};','control.mode=opts.mode;control.slew=opts.slew;control.amount=opts.amount;predicted=0;in.fit={};')
change('stats.samples += n;','''rec.packets.push_back({last_packet,stamp*.0001,double(position),double(stats.samples),double(n),double(flags),control.input.residual});
 stats.samples += n;''')
change('            drain();\n            if (which', '            rec.wake.push_back({t,double(which),double(GetCurrentProcessorNumber())});drain();\n            if (which')
change('blocked += now() - before_wait;', 'blocked += now() - before_wait;rec.wake.push_back({now(),double(res+10),double(GetCurrentProcessorNumber())});')
change('            BYTE *buf;', '            double before=now();BYTE *buf;')
change('if (ok && restart && active)','double release=now();if (ok && restart && active)')
change('stats.work.add(cost);','''stats.work.add(cost);
rec.output.push_back({t,last_packet,before,release,expected,fill_at_restart,ring.frames(),ring.ppm,
  double(stats.stamps.written-n),double(stats.samples),double(n),double(pad),double(ring.under),double(ring.over),
  double(stats.gap),double(stats.late),double(ok),double(restart),double(stats.resyncs),stats.skipped,
  control.ref,deadline,control.guard,control.input.epoch,control.output.residual,control.drift,control.feed,control.target,control.danger,control.reduction,control.error,cost,double(GetCurrentProcessorNumber()),double(in.rate()),double(out.rate()),packet,period});''')
(d/'test_audio.hpp').write_text(s)
s=Path('lab/pilot.hpp').read_text()
a=s.index('    vector<hit> hits;');b=s.index('    int',a) if False else s.index('    void sample',a)
s=s[:a]+'''    bool input;
    explicit detector(bool source):input(source){}
    double energy=0;
    void flush(){
      if(pending.id>=0)(input?rec.source_hits:rec.sink_hits).push_back({double(pending.id),pending.qpc,pending.arrival,double(pending.pos),pending.score,double(pending.flags)});
      pending.id=-1;
    }
'''+s[b:]
s=s.replace('packets.push_back({at, pos, stamp, n, flags});','(input?rec.src:rec.dst).push_back({at,double(pos),stamp*.0001,double(n),double(flags)});')
s=s.replace('codes[id].ref','codes[id%4].ref')
a=s.index('    void save(');b=s.index('    stream src, a, b;',a)
s=s[:a]+'''};
void run(const wstring& id,const wstring& dest,std::atomic<bool>& done,std::atomic<bool>& primed){
    apartment com;
'''+s[b:]
a=s.index('    vector<code> codes');b=s.index('    UINT64 written',a)
s=s[:a]+'''    vector<code> codes(4);
    detector da(true),db(false);
'''+s[b:]
s=s.replace('auto &mark = codes.at(latest);','auto &mark=codes[latest%4];mark.init(latest);mark.play=0;')
s=s.replace('            }\n            float x = k < length ? codes[latest].emit[k] * .00025f : 0.f;', '''                rec.emit.push_back({double(latest),mark.submit,mark.play,double(late)});
            }
            float x=(k<length?codes[latest%4].emit[k]*.00025f:0.f)+.00002f*float(sin((index%48000)*(2*3.141592653589793*997/48000)));''')
a=s.index('    double t = now(), halt =')
s=s[:a]+'''    HANDLE ev[]={src.ready.h,a.ready.h,b.ready.h};
    double start=now();
    while(!done){
        auto i=WaitForMultipleObjects(3,ev,FALSE,1000);
        if(i==0)generate();else if(i==1)da.drain(a,ca.Get(),codes,latest);else if(i==2)db.drain(b,cb.Get(),codes,latest);else throw HRESULT(AUDCLNT_E_DEVICE_INVALIDATED);
        if(!primed&&now()-start>=500)primed=true;
    }
    da.flush();db.flush();src.client->Stop();a.client->Stop();b.client->Stop();
}
}
'''
assert 'rec.emit.push_back' in s
(d/'codes.hpp').write_text(s)

s=(d/'test_audio.hpp').read_text()
change('bool ok=ring.pull','auto tap=rec.begin_block(n);bool ok=ring.pull')
change('out.encode(buf+i*out.fmt.w->nBlockAlign,x);','if(tap)tap->data[i]=x.l;out.encode(buf+i*out.fmt.w->nBlockAlign,x);')
change('stats.stamps.written += n;', '''if(tap&&ok){tap->expected=expected;tap->pos=stats.stamps.written;++rec.produce;}
stats.stamps.written+=n;''')
(d/'test_audio.hpp').write_text(s)
s=(d/'codes.hpp').read_text()
s=s.replace('bool input;', 'int input;').replace('explicit detector(bool source)', 'explicit detector(int source)').replace('(input?rec.source_hits:rec.sink_hits)','(input==2?rec.post_hits:(input?rec.source_hits:rec.sink_hits))')
s=s.replace('detector da(true),db(false);','detector da(true),db(false),dc(2);rec.opts_record=true;')
s=s.replace('if(!primed&&now()', '''while(rec.consume<rec.produce){
 auto& t=rec.transient[rec.consume%rec.transient.size()];
 for(unsigned j=0;j<t.n;j++)dc.sample(t.data[j],t.expected+j/48.,t.expected,t.pos+j,t.expected?0:4,codes,latest);
 ++rec.consume;
 }
 if(!primed&&now()''').replace('da.flush();db.flush();','da.flush();db.flush();dc.flush();')
(d/'codes.hpp').write_text(s)

