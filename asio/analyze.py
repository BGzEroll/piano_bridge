from cadence import *
import io
def trial(p):
 a=p/'cb.bin'
 h=a.exists()
 i=read(a if h else p/'in.bin',15 if h else 8)
 o=read(p/'out.bin',25)
 good=o[12]>0
 if not good.any() or i.shape[1]<3:return
 n=i[3,1]
 first=o[9]-o[6]-o[10]*(147/160)*(1+np.r_[0,o[7,:-1]]*1e-6)
 k=np.searchsorted(i[3],first+.000001,'right')-1
 available=i[0,k]
 estimated=available+(first-i[3,k])/44.1
 margin=np.r_[o[0,1:],np.nan]-o[3]
 clock=o[4]-estimated
 def ppm(a,b):
  t=a-a[0];return np.polyfit(t,b-b[0]-t,1)[0]*1e6
 mid=good & (o[0]>o[0,0]+1000)
 if mid.sum()<2:mid=good
 c=o[7,good]
 def rms(a):return np.sqrt(np.mean(a*a))
 v=[p.name,n,int(good.sum()),*dist(clock[good]),np.nanmin(margin[good]),np.mean(o[6,good]/44.1),np.min(o[6,good]/44.1),np.mean(o[21,good]*1000),np.percentile(o[21,good]*1000,99),ppm(i[0],i[3]/44.1),ppm(o[4,mid],o[8,mid]/48),rms(c),np.max(abs(c)),np.sum(~good[np.argmax(good):]),np.sum(np.diff(o[0])>15),field(p,'cpu_ms' if h else 'cpu')*100/field(p,'elapsed'),field(p,'peak_kb')]
 yield 'timing',v
 if (p/'hits.csv').exists() and not (p/'notes.txt').exists():
  a=np.loadtxt(p/'hits.csv',delimiter=',',ndmin=2)
  for j,t,stamp,score in a:
   j=int(j)
   yield 'markers',[p.name,j,t,stamp,score,stamp-o[4,j],stamp-estimated[j],stamp-available[j]]
 if not (p/'hits.csv').exists() or not (p/'notes.txt').exists() or not(p/'input.f32').exists():return
 x=np.fromfile(p/'input.f32','<f4').reshape(-1,2)
 y=np.fromfile(p/'output.f32','<f4').reshape(-1,2)
 hits=np.loadtxt(io.StringIO((p/'hits.csv').read_text().replace('\\n','\n')),delimiter=',',ndmin=2) if (p/'hits.csv').stat().st_size else np.empty((0,5))
 pos=np.cumsum(o[10]*o[12])
 def detect(x,fs,origin):
  n=int(fs*.5);a=max(0,int(origin-35*fs));b=int(origin+115*fs)
  z=x[a:b].astype(float)**2
  if len(z)<45*n:return
  rms=np.sqrt(z[:len(z)//n*n].reshape(-1,n,2).mean((1,2)))
  base=np.median(rms[5:35])
  hits=np.where((rms>max(.00022,5*base))&(np.arange(len(rms))>45))[0]
  return a+int(hits[0])*n if len(hits) else None
 for line in (p/'notes.txt').read_text().splitlines():
  if not line.startswith('note '):continue
  t,s,e,vel,ped=map(float,line.split()[1:])
  u=detect(x,44.1,np.interp(t,i[0],i[3]+n))
  w=detect(y,48,np.interp(t,o[3],pos))
  row=[p.name,vel,t,u,w]
  if u is not None:
   a=np.searchsorted(i[3]+n,u,'right')
   row.extend([i[0,a]-t,i[0,a]-t+(u-i[3,a])/44.1])
  if u is not None and w is not None and hits.size:
   a=np.searchsorted(i[3]+n,u,'right')
   b=np.searchsorted(pos,w,'right')
   r=np.argmin(abs(hits[:,0]-w))
   firstpos,expected,stamp,score,amp=hits[r]
   q=o[4,b]+(w-pos[b]+o[10,b])/48
   row.extend([o[3,b]-t,q-t,stamp+(w-firstpos)/48-t,score,w-firstpos,int(score>=.5 and abs(w-firstpos)<960),*abs(x[u:u+7000]).max(0)])
  yield 'notes',row
tabs={'timing':[['take','frames','blocks','clock','p50','p95','p99','max','minimum_margin','fifo','fifo_min','work_us','work99_us','in_ppm','out_ppm','correction_rms','peak','under','late','cpu_pct','peak_kb']],
'markers':[['take','j','sent','hit','score','bias','delta','from_first_available']],
'notes':[['take','velocity','send','input_sample','output_sample','available','estimated','submit','clock','loopback','correlation','offset','matched','L','R']]}
if __name__=='__main__':
 for p in sorted(data.glob('*/out.bin')):
  for key,row in trial(p.parent):tabs[key].append(row)
 for key,tab in tabs.items():save(key,tab)
