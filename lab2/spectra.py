"""Model and measure fractional-rate sidebands separately from the FIR numerical floor."""
from report import save,base,metrics,load,dest
import numpy as np
from scipy.signal import welch
import sys
def rms(x):return np.sqrt(np.mean(x*x))
def side(phase_rate,fs,tone):
    # Analytic demodulation of a sinusoid with the recorded rate schedule.
    # Remove the mean frequency, but keep nonconstant rate modulation.
    error=phase_rate-np.mean(phase_rate)
    p=np.cumsum(error)*1e-6/fs*2*np.pi*tone
    z=np.exp(1j*p)
    taper=np.hanning(len(z))
    a=np.abs(np.fft.fft(z*taper))/(taper.sum())
    f=np.abs(np.fft.fftfreq(len(z),d=1/fs))
    return {f'spur_{tone}_{edge}':20*np.log10(max(1e-15,np.max(a[f>=edge]))) for edge in [.5,2,10]}
def characteristics(name,v,fs):
    f,p=welch(v,fs=fs,nperseg=min(len(v),int(fs*60)))
    return dict(case=name,sec=len(v)/fs,mean=v.mean(),rms=rms(v),max_ppm=np.max(abs(v)),
                peak_cents=1200*np.max(abs(np.log2(1+v*1e-6))),rms_step=rms(np.diff(v)),
                rms_1hz_up=np.sqrt(np.sum(p[f>=1])*(f[1]-f[0])),**side(v,fs,1000),**side(v,fs,10000))
def main(tags):
    rows=[];step=[]
    for file in sorted((dest/'traces').glob('*.csv.xz')):
        a=np.genfromtxt(file,delimiter=',',names=True)
        error=a['ratio']-a['actual']
        rows.append(characteristics(file.name,error[500:],100))
        if '_k2.' in file.name:
            for i in np.flatnonzero(np.diff(a['actual']))+1:
                window=error[i:i+14000]
                settle=np.flatnonzero(np.convolve((abs(window)<20.).astype(int),np.ones(100),mode='valid')==100)
                sign=np.sign(a['actual'][i]-a['actual'][i-1])
                step.append(dict(case=file.name,t=i/100,new=a['actual'][i],settled_s=settle[0]/100 if len(settle) else None,
                        overshoot=max(0,np.max(sign*window)),max_err=max(abs(window)),tail=rms(window[-3000:])))
    for tag in tags:
        r,m=metrics(base/tag)
        if len(r.wake)<1200:continue
        # Slow reference recovered offline from the two timestamps, independent
        # of the instantaneous error fed to the controller.
        t=r.wake
        def retrospective(qpc,pos):
            i=np.searchsorted(qpc,t-30000).clip(max=len(qpc)-1)
            j=(np.searchsorted(qpc,t+30000)-1).clip(min=0)
            return ((pos[j]-pos[i])/(qpc[j]-qpc[i])-1)*1e6
        c=load(base/tag,'packets')
        ok=r.expected>0
        v=r.ppm-retrospective(c.qpc,c.position*1000/r.ir[0])+retrospective(r.expected[ok],r.written[ok]*1000/r.rate[0])
        rows.append(characteristics(tag+'-all',v,100))
        for start in range(0,len(v)-3000,3000):
            rows.append(characteristics(f'{tag}-{start//100}',v[start:start+3000],100))
    save('spectra',rows);save('steps',step)
if __name__=='__main__':main(sys.argv[1:])
