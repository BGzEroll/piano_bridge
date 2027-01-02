from pathlib import Path
root=Path(__file__).resolve().parent
ref=root.parent/'build/ref/fp40'
# Reuse the previous double reference; all script dependencies are available in fp40.
import sys
sys.path.insert(0,str(ref))
from cadence import *

def traces(p):
 return None,read(p/'out.bin',25),None
s=(ref/'signal_check.py').read_text().replace('from metrics import *','')
s=s.replace("for name in ['onset','baseline','p133','played','real0','real1']:", """for name in sorted(p.parent.name for p in data.glob('*/input.f32') if (p.parent/'output.f32').exists()):""")
exec(s)
s=(root.parent/'build/ref/fp40/quality.py').read_text()
s=s[s.index('def db('):s.index('def execute(')]
exec(s)
mod=[['name','carrier','correction_rms','peak','max_spur_gt_2Hz']]
for p in sorted(data.glob('*/out.bin')):
 o=read(p,25);c=o[7,o[12]>0]
 if len(c)<60:continue
 for hz in [1000,10000]:
  w=np.hanning(len(c))
  z=np.exp(2j*np.pi*np.cumsum((c-c.mean())*.01*hz*1e-6))
  mag=abs(np.fft.fft((z-np.average(z,weights=w))*w))/w.sum()
  sp=db(mag[abs(np.fft.fftfreq(len(c),.01))>2].max()) if np.ptp(c)>0 else 'none'
  mod.append([p.parent.name,hz,rms(c),max(abs(c)),sp])
save('modulation',mod)

# Native synthetic stereo check through the actual current resampler
import subprocess
t=np.arange(88200)/44100
tone=np.column_stack((.5*np.sin(2*np.pi*997*t),t*0)).astype('f')
tone.tofile('build/input.f32')
subprocess.run(['build/tone','build/input.f32','build/output.f32'],check=True)
out=np.fromfile('build/output.f32','f').reshape(-1,2)
z=np.fft.rfft(out[4800:52800,0].astype(float));peak=abs(z[997]);z[997]=0
save('tone',[['Hz','THDN_dB','right_max'],[997,db(np.linalg.norm(z)/peak),abs(out[:,1]).max()]])
