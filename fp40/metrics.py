from summary import *
def traces(path):
 i=read(path/'in.bin',8)
 o=read(path/'out.bin',25)
 # samples consumed from ring at entry = total written - remaining - integrated step
 good=o[12]>0
 step=np.r_[0,o[7,:-1]]*1e-6+1
 begin=o[9]-o[6]-o[10]*step*(147/160)
 k=np.searchsorted(i[3],begin+1e-6,'right')-1
 capture=i[1,k]+(begin-i[3,k])/44.1
 valid=good&(k>=0)
 if not valid.any():return i,o,{}
 nxt=np.r_[o[0,1:],np.nan]
 phase=o[0]-o[1]+(o[6]+o[10]*step*(147/160)-i[4,0])/44.1+o[11]/48
 x=(i[0]-o[0,0])%10
 off=np.angle(np.mean(np.exp(2j*np.pi*(i[0]-o[4,valid][0])/10)))*10/(2*np.pi)%10
 def est(t,p):
  return np.polyfit(t-t[0],p-(t-t[0]),1)[0]*1e6
 m=dict(clock=o[4]-capture,phase=phase,lead=o[4]-o[0],fifo=o[6]/44.1,wait=o[2]-o[0],margin=nxt-o[3],work=o[21]*1000,delta=o[7],feed=o[19],extra=o[7]-o[19],submit=(o[3]-o[2])*1000,interval=nxt-o[0],slack=o[16]-o[3])
 m={key:v[valid&np.isfinite(v)] for key,v in m.items()}
 m.update(phase0=off,breaks=o[14,-1],drift_in=est(i[1],i[2]/44.1),drift_out=est(o[4,valid],o[8,valid]/48))
 return i,o,m
def notes(path,i,o):
 src=np.fromfile(path/'input.f32','<f4').reshape(-1,2)
 dst=np.fromfile(path/'output.f32','<f4').reshape(-1,2)
 pos=np.cumsum(o[10]*o[12])
 rows=[]
 for l in (path/'notes.txt').read_text().splitlines():
  if not l.startswith('note '):continue
  t,s,e,v,ped=map(float,l.split()[1:])
  # locate first 0.5 ms RMS above -73 dBFS or 5x local tail
  def detect(x,fs,origin):
   n=int(fs*.5);a=max(0,int(origin-35*fs));b=int(origin+105*fs)
   z=x[a:b].astype(float)**2
   rms=np.sqrt(z[:len(z)//n*n].reshape(-1,n,2).mean((1,2)))
   base=np.median(rms[5:35])
   hits=np.where((rms>max(.00022,5*base))&(np.arange(len(rms))>45))[0]
   return a+int(hits[0])*n if len(hits) else None
  x=detect(src,44.1,np.interp(t,i[0],i[3]+i[4]))
  y=detect(dst,48,np.interp(t,o[3],pos))
  if x is None or y is None:continue
  a=np.searchsorted(i[3]+i[4],x,'right');b=np.searchsorted(pos,y,'right')
  peak=np.abs(src[x:x+6000]).max(0)
  rows.append([path.name,v,ped,t,s-t,i[0,a]-t,x-i[3,a],i[1,a]+(x-i[3,a])/44.1-t,o[3,b]-t,o[4,b]+(y-pos[b]+o[10,b])/48-t,*peak,x,y])
 return rows
def main():
 items=[['take','interval_from_output','in_ppm','out_ppm','resync','clock','p95','p99','max','margin_min','fifo_min','phase','corr_rms','extra_rms','work_us']]
 times=[['take','stat','N','mean','median','p95','p99','max','min','sd']]
 events=[['take','velocity','pedal','start','send_ms','packet_ms','offset','stamp_ms','submit_ms','pred_ms','peak_l','peak_r','in_sample','out_sample']]
 for path in sorted(data.glob('*/in.bin')):
  path=path.parent;i,o,m=traces(path)
  if not m: continue
  for k,v in m.items():
   if isinstance(v,np.ndarray): times.append([path.name,k,len(v),*stat(v),v.min(),v.std()])
  def rms(k):return np.mean(m[k]**2)**.5
  items.append([path.name,m['phase0'],m['drift_in'],m['drift_out'],m['breaks'],m['clock'].mean(),*np.percentile(m['clock'],[95,99,100]),min(m['margin']),min(m['fifo']),m['phase'].mean(),rms('delta'),rms('extra'),m['work'].mean()])
  if (path/'notes.txt').exists():events+=notes(path,i,o)
 save('takes',items);save('timing',times);save('notes',events)
if __name__=='__main__':main()
