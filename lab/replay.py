from analyze import load
import numpy as np
from pathlib import Path
import subprocess,sys
for tag in sys.argv[1:]:
    d=load(tag)
    c=vars(d)['in']; o=d.out
    ir=int(float(d.meta.split()[1]))
    f=Path('build-lab')/(tag+'.trace')
    t=min(o.wake[0],c.arrival[0])
    with f.open('w') as out:
        for a,n in zip(c.arrival,c.n):
            print('c',a-t,int(n),file=out)
        for a,n in zip(o.wake,o.n):
            if n==480:print('r',a-t,int(n),file=out)
    subprocess.run(['build-lab/sim',str((o.wake[-1]-t)/1000),str(f),str(ir),str(int(np.median(c.n)))],check=True)

