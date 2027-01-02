from metrics import *
results=[['run','peak_l','peak_r','stereo_corr','max_boundary_error_frames','relative_error_db','residual_dbfs','peak_abs_error','output_samples']]
for name in ['onset','baseline','p133','played','real0','real1']:
 p=data/name
 i,o,m=traces(p)
 src=np.fromfile(p/'input.f32','<f4').reshape(-1,2).astype(float)
 dst=np.fromfile(p/'output.f32','<f4').reshape(-1,2).astype(float)
 k=np.where(o[12]>0)[0]
 step=147/160*(1+np.r_[0,o[7,:-1]][k]*1e-6)
 size=o[10,k].astype(int)
 end=o[9,k]-o[6,k];start=end-size*step
 assert len(dst)==sum(size)
 delta=max(abs(start[1:]-end[:-1]))
 dif=0;power=0;peak=0
 for a in range(0,len(k),64):
  x=np.concatenate([start[j]+step[j]*np.arange(size[j]) for j in range(a,min(a+64,len(k)))])
  s=sum(size[:a]);ix=np.floor(x).astype(int)[:,None]+np.arange(-47,49)
  y=ix-x[:,None]
  h=np.sinc(y*.955)*(.42+.5*np.cos(y*np.pi/48)+.08*np.cos(2*y*np.pi/48))
  h/=h.sum(1,keepdims=True)
  valid=(ix[:,0]>=0)&(ix[:,-1]<len(src))
  ref=np.einsum('ijk,ij->ik',src[ix[valid]],h[valid])
  err=dst[s:s+len(x)][valid]-ref
  power+=np.sum(ref**2);dif+=np.sum(err**2);peak=max(peak,abs(err).max())
 results.append([name,*np.max(abs(src),axis=0),np.corrcoef(src.T)[0,1],delta,10*np.log10(dif/power),10*np.log10(dif/dst.size),peak,len(dst)])
save('signal',results)
