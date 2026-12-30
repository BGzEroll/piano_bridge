from read import *
from pathlib import Path
from collections import Counter
dest=Path('lab2/derived')

def save(name,rows):
    if not rows:return
    with open(dest/(name+'.csv'),'w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(dict.fromkeys(k for row in rows for k in row)),lineterminator='\n')
        w.writeheader()
        w.writerows(rows)
def summary(x):
    n,mu,med,p95,p99,p999,hi,lo=stat(np.array(x))
    return dict(n=n,mean=mu,p50=med,p95=p95 if n>=20 else '',p99=p99 if n>=100 else '',p999=p999 if n>=1000 else '',maximum=hi,minimum=lo)

def hits(d,key,ids):
    y=load(d,key)
    seq=np.full(len(ids),np.nan)
    count=np.bincount(y.id.astype(int),minlength=len(ids))
    valid=(count[y.id.astype(int)]==1)&((y.flags.astype(int)&4)==0)
    seq[y.id[valid].astype(int)]=y.qpc[valid]
    return seq,count

def main(tags):
    tables,phases,windows,resources,coverage,alarms,runs,loads=[],[],[],[],[],[],[],[]
    for tag in tags:
        d=base/tag
        j=json.loads((d/'run.json').read_text(encoding='utf-8-sig'))
        row=dict(run=tag,rev=j['revision'],sha=j['sha256'],exe=j['exe'],parameters=j['params'],start=j['start'],end=j.get('end'),condition=j['condition'],exit=j.get('exit'))
        runs.append(row)
        if not (d/'blocks.bin').exists() or not (d/'blocks.bin').stat().st_size:continue
        r,m=metrics(d)
        start=r.wake[0];secs=(r.wake-start)/1000
        period=np.median(r.period);packet=np.median(r.packet)
        p=load(d,'packets');w=load(d,'wake')
        t=(p.arrival-start)/1000
        phi=(r.epoch-r.ref)%packet
        unwrapped=np.unwrap(2*np.pi*phi/packet)*packet/(2*np.pi)
        # Sample conservation holds for every pair of consecutive valid pulls.
        err=r.fill-r.remaining-r.n*(r.ir/r.rate)*(1+np.r_[0,r.ppm[:-1]]*1e-6)
        mask=(r.ok>0)&(r.restart==0)
        err[~mask]=np.nan
        m.update(advance=r.reduction,feed=r.feed,estimate=r.drift,price=r.ppm-r.feed,
                 osc=r.ref-r.wake,wake_to_submit=r.release-r.wake,control_err=r.error,
                 bound_margin=r.expected-r.release-period,conserve=err)
        m['bound_margin'][r.ok==0]=np.nan
        # Independent retrospective, centered frequency references from nominal
        # positions and QPC. Use the full span if shorter than 60 seconds.
        def localfit(epoch,frame):
            i=np.searchsorted(epoch,r.wake-30000).clip(max=len(epoch)-1)
            k=(np.searchsorted(epoch,r.wake+30000)-1).clip(min=0)
            return ((frame[k]-frame[i])/(epoch[k]-epoch[i])-1)*1e6
        f_in=localfit(p.qpc,p.position*1000/r.ir[0])
        usable=(r.expected>0)&(r.ok==1)
        if usable.sum()<2:continue
        f_out=localfit(r.expected[usable],r.written[usable]*1000/r.rate[0])
        m['offline_difference']=f_in-f_out
        m['rate_error']=m['estimate']-m['offline_difference']
        m['correction_error']=r.ppm-m['offline_difference']
        m['input_prediction']=p.error
        m['input_interval']=np.r_[np.nan,np.diff(p.arrival)]
        m['packet_age']=p.arrival-p.qpc
        m['ready']=np.r_[np.nan,np.diff(r.wake)]-period
        m['advance_at_deadline']=r.deadline-r.ref
        def put(key,x):tables.append(dict(run=tag,metric=key,**summary(x)))
        for k,v in m.items():put(k,v)
        row.update(sec=secs[-1],blocks=len(r.wake),packets=len(p.arrival),wakes_per_s=len(w.t)/secs[-1],
                   first_phase=phi[0],last_phase=phi[-1],turns=(unwrapped[-1]-unwrapped[0])/packet,
                   under=r.under[-1],over=r.over[-1],gap=r.gap[-1],late=r.late[-1],resets=r.resets[-1],
                   skipped=r.skipped[-1],failed_blocks=np.sum(r.ok==0),margin_min=np.nanmin(m['margin']),
                   conservation_max=np.nanmax(abs(err)))
        flags=np.column_stack([r.under,r.over,r.gap,r.late,r.resets,r.skipped])
        for i in np.flatnonzero((np.diff(flags,axis=0,prepend=np.zeros((1,6)))!=0).any(axis=1)|(r.ok==0)|(m['margin']<0)):
            alarms.append(dict(run=tag,index=i,time=secs[i],wake=r.wake[i],last_input=r.last[i],release=r.release[i],target=r.target[i],margin=m['margin'][i],ok=r.ok[i],under=r.under[i],over=r.over[i],gap=r.gap[i],late=r.late[i],resets=r.resets[i],skipped=r.skipped[i]))
        if (d/'emit.bin').stat().st_size:
            e=load(d,'emit')
            a,na=hits(d,'source_hits',e.id);b,nb=hits(d,'sink_hits',e.id)
            c,nc=hits(d,'post_hits',e.id) if (d/'post_hits.bin').exists() else (a*np.nan,na*0)
            tm=(e.submit-start)*.001
            ind=np.searchsorted(r.wake,e.submit).clip(max=len(r.wake)-1)
            safe=(tm>=0)&(tm<=secs[-1]-.1)
            put('digital',b-a);put('post_clock',c-a);put('sink_offset',b-c)
            row.update(sent=len(e.id),complete=int(safe.sum()),matches=int(np.isfinite(b-a).sum()),post_pairs=int(np.isfinite(c-a).sum()),source_hits=int(na.sum()),source_miss=int(((na==0)&safe).sum()),sink_miss=int(((nb==0)&safe).sum()),post_miss=int(((nc==0)&safe).sum()),source_empty=int(e.late[-1]))
            for key,x,count in (('source',a,na),('output',b,nb),('pre_submit',c,nc)):
                coverage.append(dict(run=tag,point=key,events=len(count),complete=int(safe.sum()),unique_valid=int((np.isfinite(x)&safe).sum()),miss=int(((count==0)&safe).sum()),duplicate_ids=int(((count>1)&safe).sum())))
        else:
            tm=np.array([]);a=b=c=ind=np.array([])
        def section(sel,mark):
            xs=r.ppm[sel];ds=m['correction_error'][sel]
            def mean(v):return np.nanmean(v[sel])
            def rms(v):return np.sqrt(np.nanmean(v**2))
            def pair(y):
                p=y[mark];p=p[np.isfinite(p)]
                return len(p),p.mean() if len(p)>0 else ''
            n,match=pair(b-a);p,post=pair(c-a)
            return dict(blocks=len(xs),phase=mean(m['phase']),clock=mean(m['clock']),digital=match,n=n,post=post,post_n=p,
                        target=mean(r.target),reserve=mean(r.guard),water=mean(m['water']),ppm=mean(r.ppm),
                        estimate=mean(r.drift),reference=mean(m['offline_difference']),rmse=rms(ds),
                        step=rms(np.diff(xs)),cpu_cost=mean(m['cost']),min_margin=np.nanmin(m['margin'][sel]))
        for i in range(0,len(secs),max(1,int(10000/period))):
            end=min(i+max(1,int(10000/period)),len(secs));sel=slice(i,end)
            if end-i<3:continue
            marks=(tm>=secs[i])&(tm<secs[end-1]+period*.001)
            windows.append(dict(run=tag,time=secs[i],angle=unwrapped[i],danger=r.danger[i],**section(sel,marks)))
        if secs[-1]<180:continue
        for j in range(20):
            sel=(phi>=j*packet/20)&(phi<(j+1)*packet/20)
            if sel.sum()>10:phases.append(dict(run=tag,bin=j*packet/20,**section(sel,sel[ind])))
        health=np.genfromtxt(d/'health.csv',delimiter=',',names=True)
        sw=np.genfromtxt(d/'worker.csv',delimiter=',',names=True)
        for i in range(0,len(health)-10,60):
            z=health[i:i+61]
            x,y=z[0],z[-1]
            duration=y['qpc']-x['qpc']
            s=sw[(sw['time']>=x['qpc'])&(sw['time']<=y['qpc'])]
            cs=(s['cs'][-1]-s['cs'][0])*1000/(s['time'][-1]-s['time'][0]) if len(s)>1 else ''
            resources.append(dict(run=tag,time=(x['qpc']-start)/1000,rss=y['rss'],private=y['private'],peak=y['peak'],handles=y['handles'],
                cpu=100*(y['cpu_ms']-x['cpu_ms'])/duration,audio=100*(y['thread_ms']-x['thread_ms'])/duration,cs=cs,frames=y['ui']-x['ui'],loss=y['dropped']))
        for name in sorted(base.glob(tag+'-*')):
            import re
            txt=(name/'console.txt').read_text()
            lo,hi=map(float,re.search(r'start=([\d.]+) end=([\d.]+)',txt).groups())
            sel=(r.wake>=lo)&(r.wake<=hi)
            if sel.sum()<3:continue
            mark=(e.submit>=lo)&(e.submit<=hi)
            loads.append(dict(run=tag,scenario=name.name,begin=(lo-start)/1000,end=(hi-start)/1000,**section(sel,mark),under=np.ptp(r.under[sel]),late=np.ptp(r.late[sel])))
    for name,items in [('runs',runs),('metrics',tables),('phase',phases),('window',windows),('resources',resources),('detection',coverage),('faults',alarms),('loads',loads)]:save(name,items)
if __name__=='__main__':main(sys.argv[1:] or sorted(p.parent.name for p in base.glob('*/run.json')))
