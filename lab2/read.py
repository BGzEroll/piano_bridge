from pathlib import Path
import numpy as np,sys,os,csv,json,math,lzma
from types import SimpleNamespace as NS
base=Path("build-cycle/raw")
names={
 "blocks":"wake last before release expected fill remaining ppm written samples n pad under over gap late ok restart resets skipped ref deadline guard epoch out_res drift feed target danger reduction error cost cpu ir rate packet period",
 "packets":"arrival qpc position origin n flags error",
 "wake":"t event cpu",
 "source_hits":"id qpc arrival pos score flags","sink_hits":"id qpc arrival pos score flags",
 "emit":"id submit play late",
 "src":"arrival position qpc n flags","dst":"arrival position qpc n flags",
 "frames":"time num"}
def load(d,name):
    fields=names[name].split()
    p=Path(d)/(name+'.bin')
    if p.exists():
        z=np.memmap(p,dtype='<f8',mode='r') if p.stat().st_size else np.array([])
        z=z[:len(z)//len(fields)*len(fields)].reshape((-1,len(fields)))
    else:
        src=Path(d)/name
        z=np.concatenate([np.frombuffer(lzma.open(f,'rb').read(),'<f8').reshape((-1,len(fields))) for f in sorted(src.glob('*.xz'))])
    return NS(**dict(zip(fields,z.T)))
def stat(x):
    x=x[np.isfinite(x)]
    if not len(x):return [0]+[float('nan')]*7
    return [len(x),x.mean(),*np.percentile(x,[50,95,99,99.9]),x.max(),x.min()]
def pairs(d):
    a=load(d,'source_hits');b=load(d,'sink_hits')
    _,i,j=np.intersect1d(a.id,b.id,return_indices=True)
    good=(np.bincount(a.id.astype(int))[a.id[i].astype(int)]==1)&(np.bincount(b.id.astype(int))[b.id[j].astype(int)]==1)&((a.flags[i].astype(int)&4)==0)&((b.flags[j].astype(int)&4)==0)
    return a.qpc[i[good]],b.qpc[j[good]]-a.qpc[i[good]]
def metrics(d):
    r=load(d,'blocks');c=load(d,'packets')
    ratio=r.ir/r.rate*(1+np.r_[0,r.ppm[:-1]]*1e-6)
    first=r.samples-r.remaining-r.n*ratio
    j=np.searchsorted(c.origin,first+1e-5,side='right')-1
    last=np.searchsorted(c.origin,r.samples-1,side='right')-1
    good=(r.ok==1)&(r.expected>0)&(j>=0)&(c.qpc[j]>0)&((c.flags[j].astype(int)&4)==0)
    clock=r.expected-(c.qpc[j]+(first-c.origin[j])*1000/r.ir)
    phase=(r.wake-r.last)+(r.samples-first-c.n[last])*1000/r.ir+1000*r.pad/r.rate
    phase[r.ok==0]=np.nan;clock[~good]=np.nan
    return r,dict(clock=clock,phase=phase,ppm=r.ppm,guard=r.guard,target=r.target,deadline_margin=r.deadline-r.release,margin=np.r_[np.diff(r.wake)+r.wake[:-1]-r.release[:-1],np.nan],water=r.remaining*1000/r.ir,cost=r.cost,prediction=r.out_res,wake=np.r_[np.nan,np.diff(r.wake)],error=r.error,step=np.r_[0,np.diff(r.ppm)])
if __name__=='__main__':
    for tag in sys.argv[1:]:
        d=base/tag
        if not (d/'blocks.bin').exists():continue
        r,m=metrics(d)
        print(tag,len(r.wake),'counts',r.under[-1],r.gap[-1],r.late[-1])
        for k in ['clock','phase','ppm','guard','target','margin','cost','step']:
            print(k,np.round(stat(m[k]),4))
        if (d/'source_hits.bin').stat().st_size:
            t,v=pairs(d)
            print('coded',np.round(stat(v),4))

