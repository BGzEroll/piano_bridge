"""Usage: build-env/bin/python lab/analyze.py [run ...]. Reads only compressed artifacts."""
from pathlib import Path
import csv,io,sys,json,tarfile,re
import numpy as np
from types import SimpleNamespace as NS

root=Path(__file__).resolve().parent
save=root/'derived'
save.mkdir(exist_ok=True)
def load(run):
    data={}
    with tarfile.open(root/'data'/f'{run}.tgz') as f:
        for m in f:
            if not m.isfile():continue
            name=Path(m.name).name
            raw=f.extractfile(m).read()
            if not raw.strip():continue
            if name.endswith('.csv'):
                stream=io.BytesIO(raw.replace(b'"',b'').replace(b'\\n',b'\n'))
                names=stream.readline().decode().strip().split(',')
                if stream.tell()>=len(raw):continue
                v=(np.genfromtxt if name=='load.csv' else np.loadtxt)(stream,delimiter=',',ndmin=2)
                data[name[:-4]]=NS(**dict(zip(names,v.T)))
            elif name.endswith('.txt'):
                data[name[:-4]]=raw.decode(errors="replace").replace('\\n','\n')
            elif name=='run.json':
                data['info']=json.loads(raw.decode('utf-8-sig'))
    return NS(**data)

def write(name,rows):
    if not rows:return
    with open(save/(name+'.csv'),'w',newline='') as f:
        out=csv.DictWriter(f,lineterminator='\n',fieldnames=list(dict.fromkeys(k for r in rows for k in r)))
        out.writeheader()
        out.writerows(rows)
def stats(values):
    v=np.asarray(values)
    v=v[np.isfinite(v)]
    if not len(v):return dict(n=0)
    d={'n':len(v),'mean':v.mean(),'sd':v.std(),'min':v.min(),'max':v.max()}
    for q in [1,50,95,99,99.9]:
        d[f'p{q}']=np.percentile(v,q) if len(v)>=round(100/min(q,100-q)) else ''
    return {k:round(float(x),6) if k!='n' and x!='' else x for k,x in d.items()}

def match(d):
    # Match code identity, never choose the nearest time or largest of several hits.
    def group(tap):
        result={}
        for i,k in enumerate(tap.id):result.setdefault(int(k),[]).append(i)
        return result
    a,b=d.source,d.sink
    x,y=group(a),group(b)
    for j,k in enumerate(d.emit.id.astype(int)):
        row=dict(id=k,submit=d.emit.submit[j],src=len(x.get(k,[])),dst=len(y.get(k,[])))
        if row['src']==row['dst']==1:
            i,l=x[k][0],y[k][0]
            row.update(a=a.qpc[i],b=b.qpc[l],score_a=a.score[i],score_b=b.score[l],flags=int(a.flags[i])|int(b.flags[l]))
            if not row['flags']&4:
                row.update(delta=b.qpc[l]-a.qpc[i],delivery=b.arrival[l]-a.arrival[i])
                if d.emit.play[j]:row['direct']=a.qpc[i]-d.emit.play[j]
        yield row

def stages(d):
    o=d.out;c=vars(d)['in']
    # Reconstruct first output frame's actual fractional read cursor.
    step=(1+1e-6*np.r_[0,o.ppm[:-1]])*d.ir/d.orr
    first=o.samples-o.remaining-o.n*step
    i=np.searchsorted(c.index,first+1e-5,side='right')-1
    valid=(i>=0)&(o.ok==1)&(o.expected>0)&(c.qpc[i]>0)&((c.flags[i].astype(int)&4)==0)
    cap=c.qpc[i]+(first-c.index[i])*1000/d.ir
    def mask(a):return np.where(valid,a,np.nan)
    return NS(first=first,valid=valid,age=mask(c.arrival[i]-cap),residence=mask(o.release-c.arrival[i]),
              lead=mask(o.expected-o.release),clock=mask(o.expected-cap),phase=mask(o.wake-o.last+(o.samples-first-c.n[np.searchsorted(c.index,o.samples-1,side='right')-1])*1000/d.ir+o.pad*1000/d.orr))

def analyze(run,d,summary,metrics,errors,windows,hits):
    info=d.info
    row=dict(run=run,revision=info['revision'][:12],exe=info['exe'],sha=info['sha256'],args=info['params'],condition=info['condition'],start=info['start'],exit=info['exit'])
    summary.append(row)
    def metric(tag,values):
        metrics.append(dict(run=run,metric=tag,**stats(values)))
    if hasattr(d,'out'):
        begin,d.ir,d.orr,d.ip,d.op,cpu,rss,peak=map(float,d.meta.split())
        o=d.out;c=vars(d).get('in')
        if c is None:return
        t=o.wake-o.wake[0];duration=t[-1]*.001
        st=stages(d)
        row.update(seconds=round(duration,4),ir=d.ir,orr=d.orr,ip=d.ip,op=d.op,cpu=round(cpu/10/duration,4),rss=rss,peak=peak,
                   hz=round(len(d.wake.t)/duration,2),under=int(o.under[-1]),over=int(o.over[-1]),late=int(o.late[-1]),gap=int(o.gap[-1]),ok=int(sum(o.ok)),blocks=len(t))
        if hasattr(d,'worker') and len(d.worker.cs)>1:
            w=d.worker
            row.update(cs_hz=round((w.cs[-1]-w.cs[0])*1000/(w.time[-1]-w.time[0]),2),priority=np.median(w.priority))
        for k in ('age','residence','lead','clock','phase'):metric(k,getattr(st,k))
        metric('occupancy',o.remaining[o.ok==1]*1000/d.ir)
        metric('ppm',o.ppm[o.ok==1])
        metric('arrival',np.diff(c.arrival))
        metric('input_age',c.arrival-c.qpc)
        metric('wake',np.diff(o.wake))
        metric('wake_jitter',np.abs(np.diff(o.wake)-d.op))
        metric('submit',o.release-o.before)
        metric('wake_to_release',o.release-o.wake)
        metric('next_wake_margin',o.wake[1:]-o.release[:-1])
        metric('clock_margin',(o.expected-o.release-d.op)[o.expected>0])
        metric('padding',o.pad*1000/d.orr)
        if hasattr(d,'prediction'):
            metric('phase_error',o.wake-d.prediction.ref)
            metric('deadline_margin',d.prediction.deadline-o.release)
        metric('queue_delta',np.diff(o.remaining)/d.ir*1000)
        metric('release_interval',np.diff(o.release))
        metric('ratio_step',np.abs(np.diff(o.ppm)))
        metric('capture_step',np.diff(c.position))
        metric('quiet',1-o.ok)
        for j in np.flatnonzero((np.diff(o.under,prepend=0)>0)|(np.diff(o.late,prepend=0)>0)|(np.diff(o.gap,prepend=0)>0)|(np.diff(o.over,prepend=0)>0)):
            i=np.searchsorted(c.arrival,o.before[j])
            prev=c.arrival[i-1] if i else np.nan
            after=c.arrival[i] if i<len(c.arrival) else np.nan
            errors.append(dict(run=run,block=j,sec=round(t[j]/1000,5),since_start=o.wake[j]-c.arrival[0],to_last=c.arrival[-1]-o.wake[j],
                under=o.under[j],over=o.over[j],gap=o.gap[j],late=o.late[j],input_gap=after-prev,age=o.before[j]-prev,
                wake_dt=o.wake[j]-o.wake[max(0,j-1)],before=o.before[j]-o.wake[j],have=o.fill[j],demand=o.n[j]*d.ir/d.orr,ok=o.ok[j]))
        for j in range(0,len(t),500):
            q=slice(j,j+500);valid=st.valid[q]
            if not np.any(valid):continue
            windows.append(dict(run=run,sec=t[j]/1000,queue=np.mean(o.remaining[q][valid])*1000/d.ir,
                ppm=np.mean(o.ppm[q][valid]),phase=np.nanmean(st.phase[q]),clock=np.nanmean(st.clock[q]),backoff=o.backoff[q][-1]))
    if hasattr(d,'source') and hasattr(d,'sink'):
        matches=list(match(d));pairs=[p for p in matches if 'delta' in p]
        row.update(sent=len(matches),pairs=len(pairs),missing_a=sum(not p['src'] for p in matches),missing_b=sum(not p['dst'] for p in matches),
                   duplicates=sum(p['src']>1 or p['dst']>1 for p in matches))
        for k in ('delta','direct','delivery'):metric(k,[p[k] for p in pairs if k in p])
        if hasattr(d,'out') and pairs:
            ts=np.array([p['a'] for p in pairs])
            valid=np.flatnonzero(st.valid)
            if len(valid):
                idx=np.searchsorted(o.expected[valid]-st.clock[valid],ts,side='right')-1
                for p,j in zip(pairs,idx):
                    if j>=0:
                        p['clock']=st.clock[valid[j]];p['residual']=p['delta']-p['clock']
                metric('residual',[p['residual'] for p in pairs if 'residual' in p])
        hits.extend(dict(run=run,**p) for p in matches)
    if hasattr(d,'split'):metric('handoff',d.split.consume-d.split.acquire)
    if hasattr(d,'frames'):
        metric('gui_dt',np.diff(d.frames.time))
    if hasattr(d,'load'):
        metric('gpu',d.load.gpu_engine)
        metric('cpu',d.load.cpu)
    if hasattr(d,'ks_in'):
        k=d.ks_in
        metric('arrival',np.diff(k.time))
        metric('occupancy',k.queue)
        row.update(seconds=round((k.time[-1]-k.time[0])/1000,4),packets=len(k.n))
        data=re.search(r'under=(\d+) over=(\d+)',d.console)
        if data:row.update(under=int(data[1]),over=int(data[2]))
        if hasattr(d.ks_out,'wake100ns'):metric('wake_to_submit',d.ks_out.time-d.ks_out.wake100ns/10000)
        if hasattr(d.ks_out,'wake100ns'):
            o=d.ks_out
            j=np.searchsorted(k.time,o.time,side='right')-1
            v=(j>=0)&(o.silent==0)
            metric('ks_phase',o.wake100ns[v]/10000-k.time[j[v]]+o.queue[v]+(o.n[v]-k.n[j[v]])/48)
        metric('block_ms',k.n/48)
        metric('ks_silent',d.ks_out.silent if hasattr(d.ks_out,'silent') else d.ks_out.flags)
    if hasattr(d,'capture'):
        c=d.capture
        for key in sorted(set(zip(c.mode,c.hz,c.us))):
            m=(c.mode==key[0])&(c.hz==key[1])&(c.us==key[2])
            tag='-'.join(str(int(x)) for x in key)
            metric('cap-arrival-'+tag,np.diff(c.arrival[m]))
            metric('cap-discontinuity-'+tag,c.flags[m].astype(int)&1)
    if hasattr(d,'counter'):
        for k in ('cpu','dpc','isr','switches','queued','interrupts'):metric(k,getattr(d.counter,k))

if __name__=='__main__':
    tables=[[] for _ in range(5)]
    for run in sys.argv[1:] or sorted(f.stem for f in (root/'data').glob('*.tgz')):
        analyze(run,load(run),*tables)
    for name,rows in zip(['runs','metrics','errors','trend','matches'],tables):write(name,rows)
