from summary import *
from metrics import traces
import subprocess as sp
root=data.parent.parent
def db(x):return 20*np.log10(np.maximum(x,1e-18))
def rms(x):return np.sqrt(np.mean(x**2))
def bank(taps,ph,actual=True):
 def coeff(p):
  x=np.arange(taps)-taps//2+1-p[:,None]
  h=np.sinc(.955*x)*(.42+.5*np.cos(2*np.pi*x/taps)+.08*np.cos(4*np.pi*x/taps))
  if actual:h=h.astype('f').astype(float)
  h/=h.sum(axis=1,keepdims=True)
  return h.astype("f") if actual else h
 p=np.arange(160)/160; a=np.floor(p*ph)
 u=coeff(a/ph);v=coeff((a+1)/ph)
 return u+((p*ph-a)[:,None].astype('f'))*(v-u)
resp=[['taps','phases','ahead_ms','ripple_db','gain20k_db','worst_stop_24_44k_db','phase_max_rad','gd_error_us','max_image_db']]
for taps,ph in [(64,640),(80,640),(96,512),(96,640),(128,640)]:
 h=bank(taps,ph).astype(float)
 hz=np.arange(20,20001,10)
 t=np.arange(taps)-taps//2+1
 z=(h@np.exp(2j*np.pi/44100*t[:,None]*hz))*np.exp(-2j*np.pi/44100*np.arange(160)[:,None]/160*hz)
 a=db(abs(z));ang=np.unwrap(np.angle(z),axis=1)
 # Equivalent 160x prototype reconstructed in exact rational order
 proto=h[::-1].T.ravel()
 stop=abs(np.fft.rfft(proto,524288))/160
 f=np.fft.rfftfreq(524288,1/(44100*160))
 resp.append([taps,ph,taps/88.2,np.ptp(a),a[:,-1].mean(),db(max(stop[(f>=24000)&(f<44100)])),abs(ang).max(),abs(np.diff(ang,axis=1)).max()/(2*np.pi*10)*1e6,db(abs(np.fft.fft(z,axis=0)[1:]).max()/160)])
save("response",resp)
def execute(tag,x):
 path=root/'build'/('dsp'+tag)
 x.astype('<f4').tofile(str(path)+'.in')
 sp.check_output([root/'build'/(tag+'.native'),str(path)+'.in',str(path)+'.out'])
 return np.fromfile(str(path)+'.out','<f4').reshape(-1,2).astype(float)
def reference(x,n,taps=320):
 # double precision windowed sinc. Match the same cutoff, vary transition width.
 p=bank(taps,160,False)[(np.arange(160)*147)%160]
 out=np.zeros((n,2))
 for k in range(160):
  sel=np.arange(k,n,160)
  j=sel*147//160
  idx=j[:,None]+np.arange(taps)-taps//2+1
  out[sel]=np.einsum('ijk,j->ik',np.where(((idx>=0)&(idx<len(x)))[:,:,None], x[np.clip(idx,0,len(x)-1)],0),p[k])
 return out
quality=[['tag','segment','rms_error_dbfs_96','relative_error_db_96','relative_error_db_320','peak_abs_err','cross_peak','max_adjacent']]
src=np.fromfile(data/'baseline/input.f32','<f4').reshape(-1,2)[:8*44100].astype(float)
t=np.arange(88200)/44100
tone=np.column_stack([.5*np.sin(2*np.pi*997*t),t*0])
imp=tone*0;imp[4410,0]=1
for name,x in [('piano',src),('997Hz',tone),('impulse',imp)]:
 for tag in ['base','fast']:
  y=execute(tag,x);n=len(y)
  if tag=='base':a,b=[reference(x,n,k) for k in [96,320]]
  segments=[(name,slice(256,-256))]
  if name=='piano':segments.extend([('attack',slice(48841,49930)),('tail',slice(295000,336000))])
  for label,s in segments:
   err=(y-a)[s]
   quality.append([tag,label,db(rms(err)),db(rms(err)/rms(a[s])),db(rms((y-b)[s])/rms(b[s])),abs(err).max(),abs(y[:,1]).max() if label in ['997Hz','impulse'] else '',np.max(abs(np.diff(y[s],axis=0)))])
  if name=='997Hz':
   s=slice(4800,52800);w=np.fft.rfft(y[s,0]);w[997]=0
   print(tag,'997Hz THD+N dB',db(np.linalg.norm(w)/(48000*.25)))
  if name=='impulse':print(tag,'impulse peak at',np.argmax(abs(y[:,0])))
save("quality",quality)
mod=[['run','hz','ppm_rms','step_rms','max_cents','side_0.5','side_2','side_5']]
for name in ['baseline','runA','p133','lock20','final']:
 path=data/name
 if not path.exists():continue
 _,o,m=traces(path)
 c=m['delta'];w=np.hanning(len(c))
 for hz in [1000,10000]:
  # remove carrier bias, report strongest modulation spur, not FFT leakage of unmodulated carrier
  phase=np.cumsum(c-c.mean())*.01*hz*1e-6
  osc=np.exp(2j*np.pi*phase);z=np.abs(np.fft.fft((osc-np.average(osc,weights=w))*w)/w.sum())
  f=abs(np.fft.fftfreq(len(c),.01))
  mod.append([name,hz,rms(c),rms(np.diff(c)),np.max(abs(1200*np.log2(1+c*1e-6))),*[db(max(z[f>v])) if np.ptp(c)>0 else "no modulation" for v in [.5,2,5]]])
save("modulation",mod)

