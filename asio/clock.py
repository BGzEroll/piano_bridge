from cadence import *
def ppm(t,nom):
 x=t-t[0]
 return np.polyfit(x,nom-nom[0]-x,1)[0]*1e6
rows=[['name','n','indirect_pos_ppm','system_ppm','system_step_zero','timeInfo','position_fail','unique_threads','callback_us','p50','p95','p99','max','max_batch_size','raw_min_margin','cpu_ms','render_ms','peak_kb']]
for p in sorted(data.glob('*/cb.bin')):
 a=read(p,15)
 if a.shape[1]<20:continue
 t,end,b,s,pos,clock,f,x,q,e,bits,h,v,cores,tid=a
 r=p.parent
 margin=None
 if (r/'out.bin').exists():
  o=read(r/'out.bin',25);valid=o[12,:-1]>0
  if valid.any():margin=np.min((o[0,1:]-o[3,:-1])[valid])
 rows.append([r.name,len(t),ppm(t,x/44.1),ppm(q,x/44.1),np.sum(np.diff(q)==0),sum(pos>=0),sum(e!=0),len(set(tid)),*dist((end-t)*1000),np.diff(np.r_[0,1+np.where(np.diff(t)>.3)[0],len(t)]).max(),margin,field(r,'cpu_ms'),field(r,'render_cpu'),field(r,'peak_kb')])
save('clock',rows)
for p in ['best','final441','steady','main7','fresh','marker441','b147','b64','b32']:
 if not (data/p/'out.bin').exists():continue
 o=read(data/p/'out.bin',25);valid=o[12]==1
 print(p,'phase',dist((o[0]-o[1]+o[6]/44.1+10-(441 if p.startswith(('main','steady','fresh')) else read(data/p/'cb.bin',15)[3,1])/44.1)[valid]),'cpu',field(data/p,'cpu_ms'))
