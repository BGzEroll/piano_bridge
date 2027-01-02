from cadence import *
r=read(data/'fresh/out.bin',25)
wake=(r[0]-r[0,0])[3:]
rows=[['take','offset','deadline','required_guard','fails_0','fails_12','fails_24','fails_48','clock_min','clock_avg','predicted_delay']]
for path in sorted(data.glob('c*-*/cb.bin')):
 a=read(path,15)
 if a.shape[1]<100:continue
 p=path.parent
 t=a[1]-field(p,'launch')
 n=a[3,1]
 for offset in np.arange(0,10,.5):
  w=wake[(wake>t[0]+20)&(wake<t[-1]-20)]
  if len(w)<60:continue
  j=np.arange(len(w))
  for budget in [0,6.,7.5,8.,8.4,8.7,9.]:
   frames=np.searchsorted(t+offset,w+budget)*n
   rel=frames-441*j
   anchor=min(rel[:40])
   loss=anchor-rel[40:]
   first=np.min(rel)+441*(j-1)-48
   cb=np.floor(first/n).astype(int)
   delay=w+19.98-t[cb]-offset-(first-cb*n)/44.1
   # Stage delay from hypothetical sampling of frame zero: only differences useful.
   rows.append([p.name,offset,budget,max(loss),*[sum(loss>v) for v in [0,12,24,48]],delay.min(),delay.mean(),delay.mean()+n/44.1])
save('replay',rows)
for name in ('c32-0','c44-0','c64-0','c128-0','c132-0','c147-0','c441-0'):
 a=[r for r in rows if r[0]==name and r[2]==8.4]
 print(name,'mean',np.mean([r[-1] for r in a]),'max_missing',max(r[3] for r in a),'best',min((r[-1],r[1]) for r in a))
