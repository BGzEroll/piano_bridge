from pathlib import Path
s=Path("fp40/trace.py").read_text()
s=s[:s.index("replace('f.Format")] +s[s.index("replace('                stats.samples"):]
s=s[:s.index("replace('        check(in.client")] +s[s.index("replace('            double deadline"):]
s=s.replace("Path('build/traced.hpp')","Path('build/current.hpp')")
s=s.replace("ok ? out.playout(written)","ok ? (paired ? at_wake : out.playout(written))")
s+='\ns=s.replace("edge + 9.2 - now()","edge+(rec.delay<0?9.2:rec.delay)-now()")\nPath("build/current.hpp").write_text(s)'
exec(s)
Path('build/observed.cpp').write_text(Path('fp40/bench.cpp').read_text().replace('traced.hpp','current.hpp'))
p=Path('build/current.hpp')
s=p.read_text().replace("auto hr = capture->GetBuffer","double before_read=now();auto hr = capture->GetBuffer")
s=s.replace("double(flags),control.input.epoch,control.input_rate.ppm","double(flags),before_read,control.input_rate.ppm")
p.write_text(s)
