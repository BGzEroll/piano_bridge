from measure import *
rr=np.genfromtxt(data/'resources.csv',delimiter=',',names=True)
s=rr[rr['roles']==2]
with open(root/'resources.txt','w') as f:
 for k in ['ws_bytes','private_bytes','handles']:
  v=s[k]
  print(k,'min avg max first last',int(v.min()),round(v.mean(),1),int(v.max()),int(v[0]),int(v[-1]),file=f)
 print("combined_cpu_pct",round(100*(s['cpu_ms'][-1]-s['cpu_ms'][0])/(s['ms'][-1]-s['ms'][0]),4),file=f)
summary=[['frames','callbacks','mean','median','p95','p99','max','sd','batch_median','batch_p99','burst','low8_nonzero','misaligned_samples','callback_us','p99_us','peak_callback_us','driver_latency_frames']]
import re
for size in [32,44,64,441]:
 pairs=[(p.parent,read(p,15)) for p in sorted(data.glob('t*/cb.bin')) if p.stat().st_size and read(p,15)[1,3]==size]
 dt=np.concatenate([np.diff(a[:,0]) for p,a in pairs])
 cost=np.concatenate([a[:,1]-a[:,0] for p,a in pairs])*1000
 bt=np.concatenate([np.diff(a[:,0][np.r_[True,np.diff(a[:,0])>.3]])for p,a in pairs])
 low=sum(np.count_nonzero(a[:,10].astype(np.uint32)&255)for p,a in pairs)
 non=0
 for p,a in pairs:
  x=np.fromfile(p/'input.f32','<f4')*2**23;non+=np.sum(x!=np.round(x))
 lat=re.search(r'latency_in=(\d+)',(pairs[0][0]/'log.txt').read_text())
 summary.append([size,len(cost),*stats(dt)[1:],np.median(bt),np.percentile(bt,99),sum(dt<.3),low,non,*[cost.mean(),np.percentile(cost,99),cost.max()],lat[1] if lat else ''])
save('callbacks',summary)
