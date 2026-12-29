"""Render the experimental report; no samples or device IDs required."""
import csv
from pathlib import Path
import numpy as np
import matplotlib as mpl
mpl.use("Agg")
from matplotlib import pyplot as plt, font_manager
import subprocess
font = subprocess.check_output(['fc-match','-f','%{file}',':lang=zh'],text=True)
font_manager.fontManager.addfont(font)
family=font_manager.FontProperties(fname=font).get_name()
from analyze import root,save,load,stats,write
charts=root/"figures";charts.mkdir(exist_ok=True)
mpl.rcParams.update({'font.family':[family,'DejaVu Sans'],'axes.unicode_minus':False,'axes.spines.top':False,'axes.spines.right':False,'axes.spines.left':False,'axes.spines.bottom':False,'axes.titlelocation':'left','axes.titleweight':'normal','axes.labelcolor':'#415568','axes.titlesize':13,'xtick.color':'#536578','ytick.color':'#536578','axes.titlecolor':'#142a44','legend.frameon':False,'font.size':10})
blue,green,red,gray='#375894','#008978','#ca593a','#576879'
def rows(name):
    with open(save/(name+'.csv')) as f:return list(csv.DictReader(f))
def fig(n=2,height=3.6):
    f,axes=plt.subplots(1,n,figsize=(12,height),layout='constrained')
    for a in np.atleast_1d(axes):
        a.tick_params(length=0,pad=6);a.grid(alpha=.2,axis='y');a.set_axisbelow(True)
    return (f,*np.atleast_1d(axes))
def finish(f,n):
    f.savefig(charts/(n+'.png'),dpi=165,facecolor='white',bbox_inches='tight');plt.close(f)
def v(data,r,col):return np.array([float(x[col]) for x in data if x['run']==r and x.get(col)])
m=rows('matches');tr=rows('trend')
f,a,b=fig()
for tag,label,col in [('q0','基线',blue),('steady','候选',green),('edge4','激进短测',red)]:
    x=np.sort(v(m,tag,'delta'));a.plot(x,np.arange(1,len(x)+1)/len(x),color=col,lw=2,label=f'{label}  n={len(x)}')
a.set(xlabel='数字回环差值（ms）',ylabel='累积概率',title='X41Q → SHINE   /   编码回环分布')
a.legend(loc='center',bbox_to_anchor=(.4,.4))
p=rows("metrics")
def avg(tag,kind):return next(float(x["mean"]) for x in p if x['run']==tag and x['metric']==kind)
for i,(run,c) in enumerate([('q0',blue),('steady',green)]):
    x=[avg(run,k) for k in ('phase','clock','delta')]
    b.barh(np.arange(3)+(.18 if i==0 else -.18),x,.31,color=c,label=['基线','候选'][i])
    for j,t in enumerate(x):b.text(t+.25,j+(.18 if i==0 else -.18),f'{t:.2f}',va='center',color=c)
b.set(yticks=range(3),yticklabels=['内部相位','流时钟','双回环'],xlabel='均值（ms）',xlim=(0,37),title='三种口径分别比较   /   不相加')
b.legend(loc='lower right')
finish(f,'latency')
f,a=fig(1,3.1)
a.grid(False)
for i,(name,tag,c) in enumerate([('稳定基线','q0',blue),('候选','q1',green)]):
    age,res,lead=[avg(tag,k) for k in ('age','residence','lead')]
    x=[age,age+res,0,age+res+lead,avg(tag,'delta')]
    a.hlines(1-i,-20,36,color='#d4dfe8')
    for j,(val,s) in enumerate(zip(x,['取到包','提交','输入帧时间戳','预计播放','对应输出回环'])):
        a.scatter(val,1-i,c=c,s=33)
        a.text(val,1-i+(.13 if j!=1 else -.18),f'{s}  {val:.2f}',ha='center',color=c,fontsize=9)
a.axvline(0,color=gray,lw=.75,ls='--')
a.set(yticks=[0,1],yticklabels=['候选','稳定基线'],ylim=(-.36,1.42),xlabel='相对输入帧时间（ms）',title='同一帧在两条时间线上的位置   /   回环允许提前交付')
finish(f,'timeline')
f,a,b=fig()
step=np.genfromtxt(save/'step.csv',delimiter=',',names=True)
s=step[step['input_ms']==3]
a.plot(s['ms']/1000,s['actual'],c=gray,ls='--',label='输入时钟真值')
a.plot(s['ms']/1000,s['ppm'],c=green,label='PI 修正',lw=.9)
a.set(xlabel='时间（s）',ylabel='ppm',title='模拟   /   3 ms 输入与 10 ms 播放')
a.legend(loc='upper right')
summary=[]
for period in (1,3,10):
    s=step[step['input_ms']==period]
    for t in (30,90,150):
        c=s[(s['ms']>=1000*t)&(s['ms']<1000*(t+30))]
        cond=np.abs(c['ppm']-c['actual'])<20
        pos=np.flatnonzero(np.convolve(cond.astype(int),np.ones(100),mode='valid')==100)
        summary.append(dict(input_ms=period,time=t,within20ppm_for1s=round(pos[0]/100,2) if pos.size else '',peak=max(abs(c['ppm']))))
write('settle',summary)
for k,col,label in [(0,blue,'基线'),(4,green,'候选模型')]:
    data=[x for x in rows('simulation') if int(x['mode'])==k and float(x['period'])==10 and int(x['in'])==48000 and int(x['out'])==48000 and float(x['drift'])<0]
    b.plot([float(x['packet']) for x in data],[float(x['delay']) for x in data],'o-',color=col,label=label)
b.set(xticks=[1,2,3,5,10],xlabel='输入周期（ms）',ylabel='相位队列均值（ms）',title='模拟   /   固定 10 ms 播放周期')
b.legend()
finish(f,'sim')
tag='steady' if len(v(tr,'steady','sec')) else 'cx1'
f,a,b=fig(height=3.4)
s=v(tr,tag,'sec')
a.plot(s,v(tr,tag,'clock'),c=blue,label='流时钟')
a.plot(s,v(tr,tag,'phase'),c=green,label='队列相位')
a.set(title=f'X41Q   /   {tag} 按约 5 秒分窗',xlabel='时间（s）',ylabel='延迟均值（ms）',ylim=(0,17))
a.legend(ncol=2)
b.plot(s,v(tr,tag,'queue'),c=green,label='出队水位')
b.set(xlabel='时间（s）',ylabel='水位（ms）',title='实际水位和速率修正')
y=b.twinx();y.plot(s,v(tr,tag,'ppm'),c=red,label='速率修正');y.set_ylabel('修正量（ppm）',color=red)
b.set_ylim(bottom=0,top=max(v(tr,tag,'queue'))*1.4);y.set_ylim(top=5);b.legend(loc='upper left');y.legend(loc='upper right')
finish(f,'trend')
# Join pressure windows and public system counters only on QPC overlap.
joined=[]
for tag in ['cx1','steady']:
    if not any(x['run']==tag for x in tr):continue
    d=load(tag);o=d.out;t=o.wake[1:]
    for loadname in ['cpuonly','gpuonly','both','combined','pressure']:
        import re
        z=load(loadname)
        start,end=map(float,re.search(r'start=([\d.]+) end=([\d.]+)',z.console).groups())
        sel=(t>=start)&(t<=end)
        if not sel.any():continue
        joined.append(dict(run=tag,stress=loadname,metric='wake',**stats(np.diff(o.wake)[sel])))
        joined.append(dict(run=tag,stress=loadname,metric='margin',**stats((t-o.release[:-1])[sel])))
        pairs=[float(x['delta']) for x in m if x['run']==tag and x.get('delta') and start<=float(x['submit'])<end]
        joined.append(dict(run=tag,stress=loadname,metric='matched',**stats(pairs)))
    for label in ['os0','os1','os2']:
        os=load(label).counter
        idx=np.searchsorted(os.qpc,t)
        keep=(idx>0)&(idx<len(os.qpc))
        if not keep.any():continue
        for kind in ('dpc','isr'):
            a=getattr(os,kind)[idx[keep]]
            late=np.abs(np.diff(o.wake)[keep]-10)
            for sel,n in [(a>0,'positive'),(a==0,'zero')]:
                if sel.any():joined.append(dict(run=tag,stress=label,metric=kind+'_'+n+'_jitter',**stats(late[sel])))
write('stress',joined)

# Stability boundaries and asymmetric-period results.
import matplotlib.colors as colors
f,a,b=fig(height=3.85)
ticks=[1,2,3,5,10]
def panel(ax,mode,label):
    vals=np.zeros((5,5));miss=np.zeros_like(vals)
    for item in rows('simulation'):
        if int(item['mode'])!=mode or item['in']!='48000' or item['out']!='48000':continue
        i=ticks.index(float(item['packet']));j=ticks.index(float(item['period']))
        vals[i,j]+=float(item['delay'])/2
        miss[i,j]+=int(item['under'])
    ax.grid(False)
    ax.imshow(vals,cmap=colors.LinearSegmentedColormap.from_list('slate',['#e0f5ed','#63c4b0','#224e76']),vmin=0,vmax=12,aspect='auto')
    ax.set(xticks=range(5),yticks=range(5),xticklabels=ticks,yticklabels=ticks,xlabel='播放周期（ms）',ylabel='采集周期（ms）',title=label)
    for i in range(5):
        for j in range(5):
            ax.text(j,i,f'{vals[i,j]:.2f}',ha='center',va='center',color='#fff' if vals[i,j]>7 else '#123447',fontsize=12)
panel(a,0,'基线模型   /   队列相位均值（ms）')
panel(b,4,'分周期候选模型   /   队列相位均值（ms）')
finish(f,'periods')
f,a,b=fig(height=3.5)
for k,c,name in [(0,blue,'基线窗口'),(6,green,'按启动相位'),(7,red,'更小保护量')]:
    pts=[x for x in rows('phase') if int(x['mode'])==k and float(x['drift'])==-5]
    ix=[float(x['initial_phase']) for x in pts]
    a.plot(ix,[float(x['initial_advance']) for x in pts],'.-',label=name,c=c)
    b.plot(ix,[float(x['first_under']) if float(x['first_under'])>=0 else 3600 for x in pts],'.-',label=name,c=c)
a.set(title='模拟   /   初始相位与调度提前量',xlabel='下一输入事件距播放唤醒（ms）',ylabel='初始提前量（ms）')
b.set(title='−5 ppm   /   首次欠载时刻，顶部表示未发生',xlabel='下一输入事件距播放唤醒（ms）',ylabel='时间（s）')
a.legend(loc='upper left',fontsize=8)
finish(f,'boundary')
