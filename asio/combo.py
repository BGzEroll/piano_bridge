from pathlib import Path
base=Path("build/ref")
s=(base/'fp40/loop.hpp').read_text()
b=(base/'build/piano.hpp').read_text()
i=s.index('        auto f=fopen')
j=b.index('        auto f=fopen')
k=b.index('        fclose(f);',j)+len('        fclose(f);')
s=s[:i]+'if(rec.y.size()){\n'+b[j:k].replace('\\\\n','\\n')+'\nreturn;}\n'+s[i:]
Path('build/combo.hpp').write_text(s)
