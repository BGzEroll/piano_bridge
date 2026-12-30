import sys,csv,numpy as np
for file in sys.argv[1:]:
 rows=list(csv.DictReader(open(file)))
 for mode in sorted(set(r["mode"] for r in rows)):
  g=[r for r in rows if r['mode']==mode]
  def col(k):return np.array([float(r[k]) for r in g])
  print(file,mode,len(g),'failed',sum(col('under')>0),'under',sum(col('under')),'delay',np.round([col('mean').mean(),col('min').min(),col('max').max()],3),'rmse',round(col('rmse').mean(),2),'step',round(col('step').mean(),3),'peak',col('peak').max())
