from pathlib import Path
import numpy as np,csv
root=Path(__file__).resolve().parent
data=root/'data'
def save(name,items):
 with open(root/(name+'.csv'),'w',newline='') as f:
  w=csv.writer(f,lineterminator='\n')
  for row in items:w.writerow([round(y,12) if isinstance(y,float) else y for y in row])
def stats(x):return [len(x),np.mean(x),*np.percentile(x,[50,95,99,100]),np.std(x)]
def read(p,n):return np.fromfile(p,'<f8').reshape(-1,n)
def measure():
 notes=[['run','frames','velocity','send','sample','end','sample_packet_ms','full_window_ms','threshold','peak_l','peak_r']]
 runs=[['run','frames','callbacks','step_errors','flags','repeat_blocks','dropouts','cpu_pct','callback_mean_us','callback_p99_us','period','p50','p95','p99','max','sd','batch_p50','batch_p99','crossings']]
 for p in sorted(data.glob('*/notes.bin')):
  d=p.parent
  if not (d/'input.f32').exists():continue
  x=np.fromfile(d/'input.f32','<f4').reshape(-1,2).astype(float)
  a=read(d/'cb.bin',15);n=int(a[1,3]);t=a[:,0]
  assert len(a)*n==len(x)
  # Per-sample search for the first 22-frame window crossing an adaptive threshold.
  # The first above-threshold sample and last required sample can be in different packets.
  energy=np.sqrt(np.convolve((x*x).mean(axis=1),np.ones(22)/22,'valid'))
  crossed=0
  for send,sent,off,v in read(p,4):
   b=np.searchsorted(t,send);j=b*n
   noise=np.median(energy[j-3200:j-1100]);threshold=max(.00022,noise*5)
   hits=np.flatnonzero(energy[j:j+4400]>threshold)
   if not len(hits):
    notes.append([d.name,n,v,send]);continue
   start=j+hits[0];end=start+21
   first=start+np.flatnonzero(np.max(abs(x[start:end+1]),axis=1)>=threshold)[0]
   crossed+=first//n!=end//n
   notes.append([d.name,n,v,send,first,end,t[first//n]-send,t[end//n]-send,threshold,*abs(x[first:first+5400]).max(0)])
  import re
  log=(d/'log.txt').read_text()
  field=lambda k:float(re.search(k+r'=([.0-9]+)',log)[1])
  blocks=x.reshape(len(t),-1)
  repeat=np.all(blocks[1:]==blocks[:-1],axis=1)&np.any(blocks[1:]!=0,axis=1)
  silent=np.all(x==0,axis=1)
  active=np.max(abs(x),axis=1)>1e-4
  gaps=sum(silent[i:i+32].all() and active[i-80:i].any() and active[i+32:i+112].any() for i in np.flatnonzero(np.diff(silent.astype(int))==1)+1 if i>=80)
  dt=np.diff(t);batches=t[np.r_[True,dt>.3]]
  runs.append([d.name,n,len(t),sum(np.diff(a[:,7])!=n),sum(a[1:,6]!=0),sum(repeat),gaps,100*field('cpu_ms')/field('elapsed'),np.mean(a[:,1]-t)*1000,np.percentile(a[:,1]-t,99)*1000,*stats(dt)[1:],*np.percentile(np.diff(batches),[50,99]),crossed])
 result=[['frames','metric','N','mean','median','p95','p99','max','sd']]
 for n in [32,44,64,441]:
  for k in (6,7):
   x=[r[k] for r in notes[1:] if r[0].startswith('t') and r[1]==n and len(r)>k]
   if x: result.append([n,notes[0][k],*stats(x)])
 for name,rows in [('onsets',notes),('runs',runs),('summary',result)]:save(name,rows)
if __name__=='__main__':measure()
