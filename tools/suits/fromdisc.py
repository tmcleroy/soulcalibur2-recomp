# SPDX-License-Identifier: GPL-3.0-or-later
"""Keeps the disc's own bytes out of the recipes. What a recipe holds that is also on the DOAXBV disc is blanked in
suits.pack.gz and listed in suits.disc.gz as (place in the pack, archive, place in the archive, length); restore() reads
it back from the player's disc. Counting rows (0 1 2 ..) and rows of one value are no data and stay.
  fromdisc.py DISC_FOLDER PACK.gz     writes both files anew (for the maintainer; from a pack restored first)
  fromdisc.py --check DISC_FOLDER PACK.gz     says whether anything of the disc is in it: before every commit of a changed pack"""
import gzip,hashlib,struct,sys
NAMES=('datahdd.afs','datadvd.afs');LEAST=32
def restore(pack,table,read):
    """pack: the blanked bytes; read(archive name, place, length) gives the disc's"""
    t=gzip.decompress(table);n,=struct.unpack_from('<I',t,32);out=bytearray(pack)
    for k in range(n):
        at,arc,o,l=struct.unpack_from('<IIII',t,36+16*k);b=read(NAMES[arc],o,l)
        if len(b)!=l:raise ValueError('short read')
        out[at:at+l]=b
    if hashlib.sha256(out).digest()!=t[:32]:raise ValueError('not the disc the recipes were made for')
    return bytes(out)
def find(P,files):
    """runs of LEAST bytes and more, at a multiple of 4 in the pack: 16 bytes of the disc at every 16th place looked up in the pack"""
    import numpy as np
    M=np.uint64(0x9E3779B97F4A7C15);p=np.frombuffer(P[:len(P)//4*4],'<u4');v=np.lib.stride_tricks.sliding_window_view(p,4)
    lo=v[:,0].astype('u8')|v[:,1].astype('u8')<<np.uint64(32);hi=v[:,2].astype('u8')|v[:,3].astype('u8')<<np.uint64(32);key=lo*M^hi
    w=np.sort(v,1);kinds=1+(np.diff(w.astype('i8'),axis=1)!=0).sum(1);step=(np.diff(v.astype('i8'),axis=1)==1).all(1)
    at_=np.nonzero((kinds>2)&~step)[0];key=key[at_];order=np.argsort(key,kind='stable');sk=key[order];at_=at_[order]*4;uk=np.unique(sk)
    done=np.zeros(len(P),bool);runs=[]
    for arc,name in enumerate(files):
        d=np.memmap(name,'u1','r')
        for at in range(0,len(d),1<<25):
            b=np.asarray(d[at:at+(1<<25)+4096]).tobytes();q=np.frombuffer(b[:len(b)//16*16],'<u8').reshape(-1,2)[:(1<<25)//16];q=q[:,0]*M^q[:,1]
            i=np.searchsorted(uk,q);i[i==len(uk)]=0
            for j in np.nonzero(uk[i]==q)[0]:
                o=int(j)*16
                for k in at_[np.searchsorted(sk,q[j]):np.searchsorted(sk,q[j],'right')]:
                    k=int(k)
                    if done[k] or b[o:o+16]!=P[k:k+16]:continue
                    l=0
                    while o-l>0 and k-l>0 and not done[k-l-1] and b[o-l-1]==P[k-l-1]:l+=1
                    r=16
                    while o+r<len(b) and k+r<len(P) and not done[k+r] and b[o+r]==P[k+r]:r+=1
                    if l+r>=LEAST:done[k-l:k+r]=True;runs.append((k-l,arc,at+o-l,l+r))
    return sorted(runs)
if __name__=='__main__':
    if sys.argv[1:2]==['--check']:
        n=find(gzip.open(sys.argv[3],'rb').read(),[sys.argv[2]+'/'+n for n in NAMES]);sys.exit('%d places hold bytes of the disc'%len(n) if n else print('nothing of the disc in it'))
    folder,f=sys.argv[1:3];P=gzip.open(f,'rb').read();runs=find(P,[folder+'/'+n for n in NAMES]);b=bytearray(P)
    for at,_,_,l in runs:b[at:at+l]=bytes(l)
    t=hashlib.sha256(P).digest()+struct.pack('<I',len(runs))+b''.join(struct.pack('<IIII',*r) for r in runs)
    with open(f,'wb') as g:g.write(gzip.compress(bytes(b),9,mtime=0))
    with open(f.replace('.pack.gz','.disc.gz'),'wb') as g:g.write(gzip.compress(t,9,mtime=0))
    print('%d places, %d bytes, now come from the disc'%(len(runs),sum(r[3] for r in runs)))
