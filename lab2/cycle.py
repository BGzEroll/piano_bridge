from report import *
d=base/'marathon';r,m=metrics(d)
ph=np.unwrap((r.epoch-r.ref)*.2*np.pi)*5/np.pi
n=np.flatnonzero(ph>=ph[0]+10)[0]; e=load(d,'emit')
a,aa=hits(d,'source_hits',e.id);b,bb=hits(d,'sink_hits',e.id);p,pp=hits(d,'post_hits',e.id)
use=(e.submit>=r.wake[0])&(e.submit<r.wake[n])
print('first complete cycle',n,stat(m['clock'][:n]),stat((b-a)[use]),stat((p-a)[use]))
v=np.genfromtxt(dest/'to_stop_phase.csv',delimiter=',',names=True)
print(np.average(v['digital'],weights=v['emits']),np.mean(v['digital']),min(v['matches']/v['emits']),max(v['matches']/v['emits']))
s=np.genfromtxt(dest/'resources.csv',delimiter=',',names=True,dtype=None,encoding='utf-8')
print('cs',np.mean(s['cs']),min(s['cs']),max(s['cs']))
for row in csv.DictReader(open(dest/'replay.csv')):
 if row['advance']=='0.8500' and row['slew']=='125':print(row['mode'],row['mean'],row['step'],row['peak'],row['under'])
