"""Deterministic adversarial control, NOT an attribution of the old outlier."""
import numpy as np,csv
from analyze import save
f=np.arange(480);ref=np.sin(1.24*f+.00085*f*f)
def filter4(x):
    return np.diff(x,n=4,prepend=np.zeros(4))
def scores(x,r):
    return np.correlate(x,r)**2 / (480*np.maximum(np.correlate(x*x,np.ones(480)),1e-10))
def legacy(sig):
    # Same 80ms strongest-peak hold and .06 acceptance as v0.3.0.
    peak=-1;hits=[];s=scores(filter4(sig),ref)
    for k,a in enumerate(s):
        if peak>=0 and k-peak>3840:
            hits.append(peak);peak=-1
        if a>.06 and (peak<0 or a>s[peak]):peak=k
    return hits
rng=np.random.default_rng(3)
with open(save/'legacy.csv','w') as out:
    w=csv.writer(out,lineterminator='\n');w.writerow(['case','delay_ms','legacy_delta','symmetric_first_delta','symmetric_peaks'])
    for label in ['clean','echo','foreign']:
        x=np.zeros(14000);x[600:1080]=ref
        y=np.zeros_like(x);y[2180:2660]=ref
        if label!='clean':
            y[2180:2660]+=.20*rng.normal(size=480)
            y[3864:4344]=ref if label=='echo' else np.sin(1.23*f+.00085*f*f)
        a,b=legacy(x),legacy(y)
        r=filter4(ref);s=scores(filter4(y),r)*480/np.dot(r,r)
        local=[k for k in range(2,len(s)-2) if s[k]>.28 and s[k]==max(s[max(0,k-60):k+61])]
        w.writerow([label,1580/48,(b[0]-a[0])/48 if a and b else '',(local[0]-600)/48 if local else '',len(local)])
