from pathlib import Path
import numpy as np,re,csv
root=Path(__file__).resolve().parent
data=root/'data'
def read(p,n):return np.fromfile(p,'<f8').reshape(-1,n).T
def save(name,tab):
 with open(root/(name+'.csv'),'w',newline='') as f:
  out=csv.writer(f,lineterminator='\n')
  for row in tab:out.writerow([round(x,11) if isinstance(x,float) else x for x in row])
def field(p,k):
 m=re.search(r'\b'+k+r'=([-0-9.]+)',(p/'log.txt').read_text())
 return float(m[1]) if m else np.nan
def dist(a):return [np.mean(a),*np.percentile(a,[50,95,99,100])]
def stats():
 rows=[['run','frames','latency','count','first','avg','median','p95','p99','max','burst','phase_range','poserr','switcherr','system_bias','sys_std','cpu','fault','xrun','nonzero','bits','equal_active','batch50','batch95']]
 for path in sorted(data.glob('*/cb.bin')):
  p=path.parent
  a=read(path,15)
  if a.shape[1]<3:
   rows.append([p.name,int((p.name.split('-')[0])[1:]),field(p,'latency_in'),a.shape[1]]);continue
  t,z,b,s,pos,clock,flags,x,q,e,bits,h,v,core,tid=a
  n=s[1];d=np.diff(t)
  batches=t[np.r_[True,d>.3]]
  delta=t-s/44.1
  active=(v[1:]>0)&(v[:-1]>0)
  rows.append([p.name,n,field(p,'latency_in'),len(t),t[0]-field(p,'launch'),*dist(d),sum(d<.3),np.ptp(delta),sum(np.diff(x)!=n),sum(np.diff(b)==0),np.median(t-q),np.std(t-q),field(p,'cpu_ms')*100/field(p,'elapsed'),field(p,'faults'),field(p,'xruns'),sum(v>0),hex(int(np.bitwise_or.reduce(bits.astype('uint32')))),sum((np.diff(h)==0)&active),*np.percentile(np.diff(batches),[50,95])])
 save('cadence',rows)
if __name__=='__main__':stats()
