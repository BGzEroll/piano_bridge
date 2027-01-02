from pathlib import Path
for name,file in [('probe_main','traced.hpp'),('probe_pair','current.hpp')]:
 p=Path('build')
 s=(p/file).read_text()
 needle="check(render->ReleaseBuffer(n, ok && !cfg.diagnostic ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));"
 assert needle in s
 s=s.replace(needle,'''unsigned id=rec.output.size();
            bool emit=ok && id>=50 && id%15==0 && n==480 && out.fmt.tag()==3 && out.fmt.w->nChannels==2;
            if(emit){
              for(unsigned j=0;j<n;j++)((float*)buf)[2*j]=((float*)buf)[2*j+1]=tap::code(id,j);
              detector.marks.push_back({id,now()});
            }
            check(render->ReleaseBuffer(n,emit?0:AUDCLNT_BUFFERFLAGS_SILENT));''')
 (p/(name+'.hpp')).write_text('#include "loop.hpp"\n'+s)
 b=Path('fp40/bench.cpp').read_text().replace('traced.hpp',name+'.hpp').replace(' audio_engine a',' detector.start(); Sleep(250); audio_engine a').replace(' a.finish();',' a.finish();detector.finish();')
 (p/(name+'.cpp')).write_text(b)

