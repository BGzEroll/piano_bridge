from cadence import *
from scipy.signal import correlate
def db(x):return 20*np.log10(max(1e-18,x))
def rms(x):return np.sqrt(np.mean(x**2))
def pcm(name):return np.fromfile(data/name/'input.f32','<f4').astype(float).reshape(-1,2)
def onset(x):return np.where(abs(x).max(axis=1)>.00022)[0][0]
base=pcm('main2')
u=onset(base);ref=base[u:u+27000]
ro=[['take','peak_l','peak_r','correlation','or24','noninteger','flat32_active','best_lag','wave_corr','relative_diff_db','attack_rms_db','tail_rms_db','HF_ratio_db','peak_step']]
for p in sorted(data.glob('*/input.f32')):
 name=p.parent.name;x=pcm(name);n=onset(x)
 seg=x[n-600:n+27600]
 lag=int(correlate(seg[:,0],ref[:,0],mode='valid').argmax())
 a=seg[lag:lag+len(ref)]
 quant=x*2**23
 f=np.abs(np.fft.rfft(a*np.hanning(len(a))[:,None],axis=0))
 hf=np.linalg.norm(f[int(12000*len(a)/44100):])/np.linalg.norm(f)
 # Exact-zero stretches bounded by active material during first 100 ms
 body=a[:4410];z=np.all(body==0,axis=1)
 ro.append([name,*np.max(abs(x),axis=0),np.corrcoef(x.T)[0,1],hex(int(np.bitwise_or.reduce(quant.astype(np.int32).ravel()))&0xffffff),np.sum(quant!=quant.round()),np.sum(np.convolve(z.astype(int),np.ones(32),mode='valid')==32),lag-600,np.corrcoef(a.ravel(),ref.ravel())[0,1],db(rms(a-ref)/rms(ref)),db(rms(a[:4400])),db(rms(a[19000:25000])),db(hf),abs(np.diff(a,axis=0)).max()])
save('pcm',ro)
