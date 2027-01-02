from pathlib import Path
s=Path("fp40/trace.py").read_text()
s=s[:s.index("replace('f.Format")] +s[s.index("replace('                stats.samples"):]
s=s[:s.index("replace('        check(in.client")] +s[s.index("replace('            double deadline"):]
s=s.replace("Path('build/traced.hpp')","Path('build/current.hpp')")
s=s.replace("ok ? out.playout(written)","ok ? (paired?at_wake:out.playout(written))")
exec(s)
Path('build/observed.cpp').write_text(Path('fp40/bench.cpp').read_text().replace('traced.hpp','current.hpp'))
