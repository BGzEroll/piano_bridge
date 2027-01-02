from cadence import *
def rows(filename):
 with open(root/filename) as f:return list(csv.DictReader(f))
notes=rows('notes.csv')
out=[['run','triggered','matched','availability_mean','p50','p95','p99','max','loop_mean','loop_p50','loop_p95','loop_p99','loop_max','loop_min','loop_sd']]
for name in sorted({r['take'] for r in notes})+['main_pool','441_pool','fine_pool','paired_main']:
 allnotes=[r for r in notes if r['take']==name or (name=='main_pool' and r['take'].startswith('main')) or (name=='441_pool' and r['take'] in ['b441','d441','e441']) or (name=='fine_pool' and r['take'] in ['f441','g441','h441','i441']) or (name=='paired_main' and r['take'] in ['main7','main8'])]
 valid=[r for r in allnotes if r['matched']=='1']
 if not valid:out.append([name,len(allnotes),0]);continue
 x=np.array([float(r['available']) for r in valid]);y=np.array([float(r['loopback']) for r in valid])
 out.append([name,len(allnotes),len(valid),*dist(x),*dist(y),min(y),y.std()])
save('comparison',out)
marks=rows('markers.csv')
out=[['run','sent','matched','mean','p50','p95','p99','max','bias','score_min']]
for name in sorted({r['take'] for r in marks}):
 a=[r for r in marks if r['take']==name];b=[r for r in a if float(r['score'])>=.5]
 if not b:out.append([name,len(a),0]);continue
 out.append([name,len(a),len(b),*dist([float(r['delta']) for r in b]),np.mean([float(r['bias']) for r in b]),min(float(r['score']) for r in a)])
save('marker_summary',out)
