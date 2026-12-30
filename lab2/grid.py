from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess,itertools,sys
d=Path("lab2/derived")
def run(args):
    return subprocess.check_output(["build-cycle/sim",*map(str,args)],text=True)
def grid(name,items):
    with open(d/(name+'.csv'),'w') as f, ThreadPoolExecutor(8) as pool:
        f.write("mode,input,output,sec,drift,jitter,phase,shape,slew,amount,n,under,first,mean,min,max,margin,correction,rmse,obs,step,peak\n")
        for s in pool.map(run,items):f.write(s)
if __name__=='__main__':
    items=[(m,i,o,170,d,j,i*.43,1,160,.85) for m in [-1,0,1,2,3] for i,o in itertools.product([1,2,3,5,10],repeat=2) for d in [-300,300] for j in [.10,.32]]
    grid(sys.argv[1],items)
    grid(sys.argv[1]+'cycle',[(m,10,10,2500,d,.1,p,0,160,.85) for m in [-1,0,1,2,3] for p in [.1,3.5,6.9,9.1] for d in [-5,5,-100,100]])

