from metrics import *
import io
dig=[['id','total','matched','minimum_correlation','loop_mean','loop_median','loop_p95','loop_p99','loop_max','loop_min','mean_clock_bias']]
events=[['run','velocity','send_ms','arrival_ms','sample_clock_ms','release_ms','expected_ms','loop_ms','score','block_distance']]
for name in ['mark0','mark1','real0','real1']:
 p=data/name
 i,o,m=traces(p)
 def capture(j):
  step=147/160*(1+o[7,j-1]*1e-6)
  first=o[9,j]-o[6,j]-o[10,j]*step
  k=np.searchsorted(i[3],first+1e-6,'right')-1
  return i[1,k]+(first-i[3,k])/44.1
 if name.startswith("mark"):
  j,t,stamp,c=np.loadtxt(p/'hits.csv',delimiter=',').T
  mask=c>.5;j=j[mask].astype(int)
  x=stamp[mask]-capture(j)
  dig.append([name,len(mask),len(j),min(c),*stat(x),x.min(),np.mean(stamp[mask]-o[4,j])])
 else:
  x,t,stamp,c,rms=np.loadtxt(io.StringIO((p/'hits.csv').read_text().replace('\\n','\n')),delimiter=',').T
  for r in notes(p,i,o):
   y=r[-1];k=np.argmin(abs(y-x))
   loop=stamp[k]+(y-x[k])/48-r[3]
   events.append([name,r[1],r[3],r[5],r[7],r[8],r[9],loop,c[k],y-x[k]])
save('markers',dig);save('digital',events)
for t in [dig,events]:
 for r in t:print(*r)
for name in ['real0','real1']:
 print(name,stat(np.array([r[7] for r in events if r[0]==name])))

