"""Lossless row-indexed, column-delta archive. No floating point conversion."""
import json,hashlib,lzma,io,sys,tarfile
from pathlib import Path
import numpy as np
from read import names,base
root=Path('lab2/data')
def sha(data):return hashlib.sha256(data).hexdigest()
def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()

def archive(name):
    src=base/name
    dst=root/name
    dst.mkdir(exist_ok=True,parents=True)
    meta={}
    binaries=sorted(src.glob('*.bin'))
    extra=[p for p in sorted(src.iterdir()) if p.suffix in ('.json','.csv','.txt') and p.name!='pid.txt']
    assert (src/'run.json').exists()
    assert 'end' in json.loads((src/'run.json').read_text(encoding='utf-8-sig'))
    with tarfile.open(dst/'metadata.tar.xz','w:xz',preset=2) as tar:
        for p in extra:
            tar.add(p,arcname=p.name)
            meta[p.name]={'size':p.stat().st_size,'sha':digest(p)}
    for p in binaries:
        cols=names[p.stem].split()
        n=p.stat().st_size//8//len(cols)
        assert n*len(cols)*8==p.stat().st_size
        blocks=[]
        meta[p.name]={'size':p.stat().st_size,'sha':digest(p),'fields':cols,'rows':n,'blocks':blocks}
        if not n:continue
        z=np.memmap(p,dtype='<u8',mode='r',shape=(n,len(cols)))
        length=int((32*1024**2)//(8*len(cols)))
        for i in range(0,n,length):
            a=z[i:i+length]
            b=a.T.copy()
            b[:,1:]^=b[:,:-1].copy()
            packed=lzma.compress(b.view('u1').reshape(len(cols),len(a),8).transpose(0,2,1).tobytes(),preset=2)
            file=dst/f'{p.stem}-{i:08}.xz'
            file.write_bytes(packed)
            blocks.append({'name':file.name,'rows':len(a),'sha':sha(packed)})
    (dst/'index.json').write_text(json.dumps(meta,indent=1)+'\n')

def verify(name,restore=False):
    d=root/name
    meta=json.loads((d/'index.json').read_text())
    if restore:(base/name).mkdir(parents=True,exist_ok=True)
    with tarfile.open(d/'metadata.tar.xz') as tar:
        for m in tar:
            assert m.name==Path(m.name).name and m.isfile()
            data=tar.extractfile(m).read()
            assert sha(data)==meta[m.name]['sha']
            if restore:(base/name/m.name).write_bytes(data)
    for file,doc in meta.items():
        if 'blocks' not in doc:continue
        assert file==Path(file).name and file.endswith('.bin')
        full=hashlib.sha256()
        with ((base/name/file).open('wb') if restore else io.BytesIO()) as f:
            for block in doc['blocks']:
                x=(d/block['name']).read_bytes()
                assert sha(x)==block['sha']
                buf=np.frombuffer(lzma.decompress(x),'u1').reshape(len(doc['fields']),8,block['rows'])
                a=buf.transpose(0,2,1).copy().view('<u8').reshape(len(doc['fields']),block['rows'])
                data=np.bitwise_xor.accumulate(a,axis=1).T.tobytes()
                full.update(data)
                if restore:f.write(data)
        assert full.hexdigest()==doc['sha'],file
    print(name, 'verified',sum(v['size'] for v in meta.values()),flush=True)
if __name__=='__main__':
    for tag in sys.argv[2:] or sorted(p.name for p in root.glob('*') if p.is_dir()):
        if sys.argv[1]=='pack':archive(tag)
        verify(tag,sys.argv[1]=='unpack')
    if sys.argv[1]=='pack':
        (root/'SHA256SUMS').write_text(''.join(f"{digest(p)}  {p.relative_to(root)}\n" for p in sorted(root.glob('*/*')) if p.is_file()))

