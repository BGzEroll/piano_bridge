import numpy as np
from pathlib import Path
import csv,re
data=Path(__file__).parent/'data'
def save(name,tab):
 with open(data.parent/(name+'.csv'),'w') as f:
  w=csv.writer(f,lineterminator='\n')
  for r in tab:w.writerow([round(x,12) if isinstance(x,float) else x for x in r])
def read(f,n):return np.fromfile(f,dtype='<f8').reshape(-1,n).T
def stat(x):return [x.mean(),*np.percentile(x,[50,95,99,100])]
def summary():
 rows=[['id','frames','packets','flags','position_breaks','mean','p50','p95','p99','max','fast','slow','age','age99','offset_span','cpu_ms']]
 for p in sorted(data.glob('c*-*/packets.bin')):
  b,t,pos,stamp,n,flags,pad,c,q,polls,peak=read(p,11)
  d=np.diff(t);S=t-pos/44.1
  cpu=float(re.search('cpu_ms=([.0-9]+)',(p.parent/'log.txt').read_text())[1])
  rows.append([p.parent.name,n[0],len(t),np.count_nonzero(flags),np.sum(np.diff(pos)!=n[:-1]),*stat(d),sum(d<n[0]/44.1*.45),sum(d>n[0]/44.1*1.7),np.mean(t-stamp),np.percentile(t-stamp,99),np.ptp(S[2:]),cpu])
 for p in sorted(data.glob('k*-*/ks.csv')):
  t,n,play,write,flags,peak=np.loadtxt(p,delimiter=',').T
  d=np.diff(t)
  rows.append([p.parent.name,n[0],len(t),np.count_nonzero(flags),'',*stat(d),sum(d<n[0]/44.1*.45),sum(d>n[0]/44.1*1.7),'','',np.ptp(t-n.cumsum()/44.1),''])
 save('cadence',rows)
 rows=[['id','N','mean','p50','p95','p99','max','lead','pad0','post480','min_next_wake','miss','clock_step99','max_lead']]
 for p in sorted(data.glob('r*-*/render.bin')):
  t,at,end,q,u,pred,w,pad,b,post=read(p,10)
  margin=t[1:]-end[:-1]
  rows.append([p.parent.name,len(t),*stat(np.diff(t)),np.mean(pred-t),sum(pad==0),sum(post==480),min(margin),sum(np.diff(t)>15),np.percentile(np.diff(u),99),max(pred-t)])
 save('render',rows)
if __name__=='__main__': summary()
