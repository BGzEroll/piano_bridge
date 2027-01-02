from metrics import *
p=data/'final'
i,o,m=traces(p)
r=[['n','in_ppm','out_ppm','diff','mad_in_ms','mad_out_ms']]
for n in [1,2,4,8,16,32,64,75]:
 for k in range(0,75- n + 1,n):
  def slope(a,b):
   s=slice(k*100,(k+n)*100)
   x=a[s]-a[s][0];y=b[s]-b[s][0]-x
   b1,b0=np.polyfit(x,y,1)
   return b1*1e6,np.median(np.abs(y-b1*x-b0))
  a,b=slope(i[1],i[2]/44.1);c,d=slope(o[4,o[12]>0],o[8,o[12]>0]/48)
  r.append([n,a,c,a-c,b,d])
save('windows',r)
for n in [1,2,4,8,16,32,64,75]:
 v=[q[3] for q in r if q[0]==n];print(n,min(v),max(v),np.std(v))
print('getbuffer',stat((i[0]-i[6])*1000),'release',stat((o[3,3:]-o[1,3:])*1000))
# Distinguish modeled rate change from relative timestamp drift.
for name in ['baseline','p133','runA','final']:
 i,o,m=traces(data/name)
 print(name,'theta',stat(m['phase']),'residual from block mean',np.std(m['delta']), 'mean delta',m['delta'].mean())

