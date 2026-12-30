from report import *
import matplotlib as mpl
mpl.use("Agg")
from matplotlib import pyplot as plt,font_manager as fm
import subprocess
font=subprocess.check_output(['fc-match','-f','%{file}',':lang=zh'],text=True)
fm.fontManager.addfont(font)
mpl.rcParams.update({'font.family':[fm.FontProperties(fname=font).get_name(),'DejaVu Sans'],'axes.unicode_minus':False,'axes.spines.top':False,'axes.spines.right':False,'axes.spines.left':False,'axes.spines.bottom':False,'axes.titlelocation':'left','axes.labelcolor':'#415568','axes.titlesize':14,'xtick.color':'#536578','ytick.color':'#536578','axes.titlecolor':'#142a44','legend.frameon':False,'font.size':10})
blue,green,red,gray='#375894','#008978','#ca593a','#596675'
def chart(n=2):
    f,ax=plt.subplots(n,1,figsize=(11,2.8*n),layout='constrained')
    for a in ax:
        a.tick_params(length=0,pad=6);a.grid(alpha=.25,axis='y');a.set_axisbelow(True)
    return (f,*ax)
figures=Path('lab2/figures');figures.mkdir(exist_ok=True)
def store(f,name):
    f.savefig(figures/(name+'.png'),dpi=158,facecolor='white',bbox_inches='tight');plt.close(f)
d=base/'marathon'
cut=float((d/'shortened.txt').read_text().strip().split('=')[1])
r,m=metrics(d)
sel=r.wake<=cut
t=(r.wake-r.wake[0])*.001
ph=np.unwrap((r.epoch[sel]-r.ref[sel])*.2*np.pi)*5/np.pi
e=load(d,'emit'); p=load(d,'packets')
x,xc=hits(d,'source_hits',e.id)
y,yc=hits(d,'sink_hits',e.id)
z,zc=hits(d,'post_hits',e.id)
active=(e.submit>=r.wake[0])&(e.submit<cut)
h=np.rec.array(np.genfromtxt(d/'health.csv',delimiter=',',names=True))
w=load(d,'wake')
rate=(ph[-1]-ph[0])/(cut-r.wake[0])*1e6
print('elapsed',t[sel][-1],'unwrapped',ph[0],ph[-1],'turns',rate,'wake/s',np.sum(w.t<=cut)/t[sel][-1])
print('integral_ms',np.sum(r.ppm[sel]*r.n[sel]/r.rate[sel])*.001,'phase cycles at',t[np.flatnonzero(ph>ph[0]+10)[0]])
print('cpu per core',np.diff(h.cpu_ms[[1,-2]])*100/np.diff(h.qpc[[1,-2]]),np.diff(h.thread_ms[[1,-2]])*100/np.diff(h.qpc[[1,-2]]))
rr=[]
for k,v in m.items():
    val=v[sel] if len(v)==len(t) else v[p.arrival<=cut]
    rr.append(dict(metric=k,**summary(val)))
for k,v in [('digital',y-x),('output_bias',y-z),('marker_clock',z-x)]:
    rr.append(dict(metric=k,**summary(v[active])))
save('to_stop',rr)
save('marker_index', [dict(id=i,submitted=at,active=int(active[i]),source=int(xc[i]),post=int(zc[i]),sink=int(yc[i]),delta=y[i]-x[i],post_delta=z[i]-x[i]) for i,at in enumerate(e.submit)])
for tag in ['basecoded']:
    a=np.genfromtxt(base/tag/'source.csv',delimiter=',',names=True)
    b=np.genfromtxt(base/tag/'sink.csv',delimiter=',',names=True)
    ids,i,j=np.intersect1d(a['id'],b['id'],return_indices=True)
    ok=(np.bincount(a['id'].astype(int))[ids.astype(int)]==1)&(np.bincount(b['id'].astype(int))[ids.astype(int)]==1)&(((a['flags'][i].astype(int)|b['flags'][j].astype(int))&4)==0)
    print('basecoded',summary((b['qpc'][j]-a['qpc'][i])[ok]))
q=np.searchsorted(r.wake,e.submit).clip(max=len(ph)-1)
byphase=[]
for l in range(20):
    use=np.floor((ph%10)*2)==l
    mark=use[q]&active
    byphase.append(dict(bin=l*.5,blocks=use.sum(),emits=mark.sum(),clock=m['clock'][sel][use].mean(),
        matches=np.isfinite((y-x)[mark]).sum(),digital=np.nanmean((y-x)[mark]),post=np.nanmean((z-x)[mark]),
        margin=m['margin'][sel][use].min(),raw_phase=m['phase'][sel][use].mean()))
save('to_stop_phase',byphase)
def mean(a):return a[:len(ph)//100*100].reshape(-1,100).mean(axis=1)
seconds=mean(t)/60
f,a,b=chart()
a.plot(seconds,mean(m['clock']),label='流时钟估算',c=blue,lw=1.3)
a.plot(seconds,mean(r.target),c=green,label='控制目标',lw=1.5)
a.plot(seconds,mean(m['phase']),color='#f2ac53',lw=.75,label='实际队列相位')
a.set(title='X41Q → SHINE    /    逐秒变化',ylabel='时间（ms）',ylim=(-5,17));a.legend(ncol=3,loc='upper left')
b.plot(seconds,mean(r.reduction),c=green,lw=1.5,label='相对固定目标的提前量')
b.plot(seconds,mean(ph)%10,c=gray,lw=1,label='相对相位（取模 10 ms）')
b.set(title='相对相位跨界时提前回收余量',ylabel='时间（ms）',xlabel='运行时间（分钟）',ylim=(-1,12));b.legend(ncol=2,loc='upper left')
store(f,'cycle')
f,a,b=chart()
a.plot(seconds,mean(r.ppm),c=red,lw=1,label='实际 ASRC 修正')
a.plot(seconds,mean(r.feed),c=blue,label='频差前馈')
a.legend(ncol=2);a.set(title='频差与延迟调整使用不同时间尺度',ylabel='ppm')
b.plot(seconds,mean(m['water']),c=green,lw=1,label='出队水位')
b.plot(seconds,mean(m['margin']),c=blue,lw=1,label='提交到下次唤醒')
b.legend(ncol=2,loc='upper left');b.set(title='水位与提交余量',ylabel='时间（ms）',xlabel='运行时间（分钟）',ylim=(-.5,14))
store(f,'rate')
f,a,b=chart()
u=np.array([v['bin']+.25 for v in byphase])
a.plot(u,[z['digital'] for z in byphase],'.-',c=blue,label='已配对双端回环')
a.plot(u,[z['post'] for z in byphase],'.-',c=green,label='提交前标记流时钟')
a.set(title='相位与匹配延迟    /    每格 0.5 ms',ylabel='时间（ms）',ylim=(0,38));a.legend(ncol=2,loc='upper left')
b.bar(u,[100*z['matches']/z['emits'] for z in byphase],.40,color=gray)
b.set(title='输出端有效配对率随相位变化',ylabel='配对率（%）',xlabel='相对相位（ms）',ylim=(0,105))
store(f,'coverage')
