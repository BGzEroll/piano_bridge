import numpy as np, re,csv,sys
from pathlib import Path
here=Path(__file__).parent
sys.path.insert(0,str(here.parent/'finalize'))
from measure import read,stats
def save(name,tab):
 with (here/(name+'.csv')).open('w') as f:
  w=csv.writer(f,lineterminator='\n')
  for row in tab:w.writerow([round(v,9) if isinstance(v,float) else v for v in row])
groups={}
onsets=[['run','velocity','midi_ms','sample','last','onset_ms','window_ms']]
summary=[['run','low_power','load','n','mean','median','p95','p99','max','sd','window_mean','callbacks','interval','p99_cb','p999_cb','max_cb','batch_mean','batch_sd','p99_batch','p999_batch','max_batch','work_us','cpu_pct','million_cycles_sec','system_pct','position_errors','duplicates','gaps','non24','faults','xruns']]
for p in sorted((here/'data').glob('lp?/cb.bin')):
 d=p.parent
 meta=(d/'params.txt').read_text()
 lp='mode=0' in meta
 load='loaded=True' in meta
 flag='00000000' if lp else '00040000'
 assert meta.count('app='+flag+' device=80000000 frames=32')==3 and 'actual_flags=80000000 actual_size=32' in (d/'cfg.txt').read_text()
 log=(d/'log.txt').read_text()
 assert 'preferred=32' in log and 'latency_in=177' in log and 'external=0' in log
 field=lambda key:float(re.search(r'\b'+key+r'=([.0-9]+)',log)[1])
 a=read(p,15)
 t=a[:,0]
 x=np.fromfile(d/'input.f32','<f4').reshape(-1,2).astype(float)
 assert len(a)*32==len(x)
 energy=np.sqrt(np.convolve((x*x).mean(1),np.ones(22)/22,'valid'))
 hit=[];windows=[]
 for send,sent,off,vel in read(d/'notes.bin',4):
  j=np.searchsorted(t,send)*32
  th=max(.00022,np.median(energy[j-3200:j-1100])*5)
  h=j+np.flatnonzero(energy[j:j+4400]>th)[0]
  first=h+np.flatnonzero(np.max(abs(x[h:h+22]),axis=1)>=th)[0]
  hit.append(t[first//32]-send);windows.append(t[(h+21)//32]-send)
  onsets.append([d.name,vel,send,first,h+21,hit[-1],windows[-1]])
 dt=np.diff(t);bt=np.diff(t[np.r_[True,dt>.3]])
 blocks=x.reshape(len(t),-1)
 rep=sum(np.all(blocks[1:]==blocks[:-1],1)&np.any(blocks[1:]!=0,1))
 zero=np.all(x==0,1);active=np.max(abs(x),1)>1e-4
 gaps=sum(zero[i:i+32].all() and active[i-80:i].any() and active[i+32:i+112].any() for i in np.flatnonzero(np.diff(zero.astype(int))==1)+1 if i>=80)
 info=(hit,windows,dt,bt,(a[:,1]-t)*1e3,len(t),field('elapsed'),field('cpu_ms'),field('cycles'),field('system_pct'),sum(np.diff(a[:,7])!=32),rep,gaps,np.count_nonzero(a[:,10].astype('uint32')&255),field('faults'),field('xruns'))
 for k in [d.name,'all','loaded' if load else 'quiet']: groups.setdefault((k,lp),[]).append(info)
for (k,lp),a in groups.items():
 hits,win,dt,bt,cost=[np.concatenate(v) for v in list(zip(*a))[:5]]
 n,ms,cpu,cycles,system,*errors=np.sum([v[5:] for v in a],axis=0)
 summary.append([k,'on' if lp else 'off',k in ['loaded','lp3','lp4','lp7','lp8'],*stats(hits),np.mean(win),n,dt.mean(),*np.percentile(dt,[99,99.9,100]),bt.mean(),bt.std(),*np.percentile(bt,[99,99.9,100]),cost.mean(),100*cpu/ms,cycles/ms/1000,system/len(a),*errors])
save('verified',summary);save('verified_onsets',onsets)
