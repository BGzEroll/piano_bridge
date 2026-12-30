from pathlib import Path
import itertools,subprocess,csv,sys
from concurrent.futures import ThreadPoolExecutor
from grid import grid,d,run
def trials():
    for i in (1,2,3,5,10):
        for o in (1,2,3,5,10):
            for m in (-3,-1,-2,0,1,2,3):
                for n,j in [(-300,.09),(300,.09),(-100,.30),(100,.30),(-5,.09),(5,.09)]:
                    for x in (.1,.54,.91):
                        yield (m,i,o,240,n,j,i*x,1 if abs(n)>5 else 0,125,.85)
def series():
    for m in (-1,-2,0,2,3):
        for rate in (-5,5,250):
            for shape in ([0,1] if abs(rate)==5 else [0,1,2,3]):
                yield (m,10,10,600,rate,.12,3.5,shape,125,.85)
def dump(args):
    m,i,o,s,r,j,x,k,sl,a=args
    path=d/f'traces/m{m}_d{r}_k{k}.csv.xz'
    import lzma
    with lzma.open(path,'wt',preset=1) as f:
        f.write('ms,actual,drift,ratio,phase,water,target,reduction,danger,guard,input_error,output_error,under\n')
        f.write(run((*args,1)))
if __name__=='__main__':
    (d/'traces').mkdir(exist_ok=True)
    grid('grid',trials())
    grid('sweep',((0,i,10,500,drift,j,p*i,1,125,a) for i in [1,2,3,10] for drift in [-300,-5,5,300] for j in [.08,.35,.65] for p in [.01,.35,.65,.92] for a in [.85,.875,.9,.925,.95]))
    grid('cycle',((m,i,10,15200,drift,.10,p*i,0,125,.85) for i in [1,2,3,10] for m in [-1,0,1,2,3] for drift in [-5,5] for p in [.1,.6]))
    grid('stress',((2,i,o,300,drift,j,i*.17,shape,slew,.85) for i in [1,2,3,10] for o in [3,5,10] for drift in [-300,-40,40,300] for j in [.15,.4,.7] for shape in [1,2] for slew in [75,125,200]))
    with ThreadPoolExecutor(6) as pool:list(pool.map(dump,series()))

