from pathlib import Path
src=Path("fp40/loop.hpp").read_text()
i=src.index('        auto f=fopen')
j=src.index('        fclose(f);',i)
src=src[:i]+'''        auto f=fopen("hits.csv","w");
        size_t base=0;
        for(auto &o:rec.output){
            if(!o[12])continue;
            auto n=(unsigned)o[10];
            double energy=0,best=0,stamp=0;
            for(unsigned k=0;k<n;k++){double v=rec.y[2*(base+k)];energy+=v*v;}
            if(energy/n>1e-7){
                auto it=std::lower_bound(mix.begin(),mix.end(),o[4]-5,[](sample a,double b){return a.stamp<b;});
                for(;mix.end()-it>=n && it->stamp<o[4]+30;it++){
                    double xy=0,y=0;
                    for(unsigned k=0;k<n;k++){
                        double v=it[k].v;xy+=v*rec.y[2*(base+k)];y+=v*v;
                    }
                    double r=xy/sqrt(energy*y+1e-30);
                    if(r>best){best=r;stamp=it->stamp;}
                }
                fprintf(f,"%zu,%.5f,%.5f,%.8f,%.7f\\\\n",base,o[4],stamp,best,sqrt(energy/n));
            }
            base+=n;
        }
''' +src[j:]
Path("build/piano.hpp").write_text(src)
for name,file in [('real_main','traced.hpp'),('real_pair','current.hpp')]:
 p=Path('build')
 s=(p/file).read_text()
 needle="check(render->ReleaseBuffer(n, ok && !cfg.diagnostic ? 0 : AUDCLNT_BUFFERFLAGS_SILENT));"
 assert needle in s
 s=s.replace(needle,'''bool emit=ok && out.fmt.tag()==3 && out.fmt.w->nChannels==2;
            if(emit)for(unsigned j=0;j<2*n;j++)((float*)buf)[j]*=.125f;
            check(render->ReleaseBuffer(n,emit?0:AUDCLNT_BUFFERFLAGS_SILENT));''')
 (p/(name+'.hpp')).write_text('#include "record.hpp"\n#include "piano.hpp"\n'+s)
 b=Path('fp40/bench.cpp').read_text().replace('traced.hpp',name+'.hpp').replace(' audio_engine a',' detector.start(); Sleep(250); audio_engine a').replace(' a.finish();',' a.finish();detector.finish();')
 (p/(name+'.cpp')).write_text(b)

