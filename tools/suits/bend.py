# SPDX-License-Identifier: GPL-3.0-or-later
"""DOAXBV's joint pieces (elbow, ankle, wrist, toes) shaped at the rest pose, from the DXC1 v7 records"""
from lib import *
def records(path):
    b=open(path,'rb').read();A=dxc.load(path)
    if not A['joints']:return {}
    at=A['joints'][0]['rest']-16;n,=struct.unpack_from('<I',b,at);at+=4;o={}
    for _ in range(n):
        part,a,bb=struct.unpack_from('<3I',b,at);at+=12
        fr=np.frombuffer(b,'<f4',40,at).astype(float);at+=160
        sc,=struct.unpack_from('<I',b,at);at+=4;st=np.frombuffer(b,'<f4',8*sc,at).reshape(sc,8).astype(float);at+=32*sc
        wc,=struct.unpack_from('<I',b,at);at+=4;w=struct.unpack_from('<%dI'%wc,b,at);at+=4*wc
        assert w[-1]==0 and bb<40;o[part]=(a,bb,fr,st,w)
    return o
un=lambda v:v/(np.linalg.norm(v) or 1)
def bend(rec,rel,P,N):
    a,b,d,st,w=rec;P,N=P.copy(),N.copy();cur=rel.copy();F=np.zeros((4,3,3));Rr,t=rel[:3,:3],rel[3,:3]
    for k in range(3):
        f0=d[8*k:8*k+3];f1=d[8*k+4:8*k+7]@Rr;F[k]=[f0,f1,un(f0+f1)]
    o=d[24:].reshape(4,4)[:,:3];F[3]=[o[0],o[1]@Rr+t,(o[2]@Rr+t+o[3])/2]
    i=s=0
    while w[i]:
        k=w[i];i+=1
        if k<16:
            u=k/16;W=np.array([(1-u)*(1-2*u),u*(2*u-1),4*u*(1-u)]);x,y,z,c=[W@F[r] for r in range(4)]
            z=un(z);y=un(y-z*(y@z));x=x-z*(x@z);x=un(x-y*(x@y));cur=np.eye(4);cur[:3,:3]=[x,y,z];cur[3,:3]=c
        while True:
            p=st[s,:3]@cur[:3,:3]+cur[3,:3];n=st[s,4:7]@cur[:3,:3];s+=1
            while w[i]!=0xffffffff:
                if w[i]<len(P):P[w[i]]=p;N[w[i]]=n
                i+=1
            i+=1
            if w[i]==0xffffffff:i+=1;break
    return P,N
_doax=lib_doax=doax
# Pieces the pack holds in the shape of another suit's body (they stop short of the cloth they are sewn to); the donor
# suit has the same mesh in the right shape. (found by borrow.py: same triangles, touches its neighbours only there)
BORROW={('helena',n):(6,(182,)) for n in(7,8,9,319,320,321,322)}
BORROW.update({('leifang',n):(122,(130,)) for n in(238,239,240,241)})
def borrow(path,out):
    b=os.path.basename(path)[:-4].split('_')
    k=(b[0],int(b[1])) if len(b)==2 and b[1].isdigit() else None
    if k not in BORROW:return out
    n,sizes=BORROW[k];_,_,src=_doax(os.path.join(os.path.dirname(path),'%s_%d.dxc'%(b[0],n)));done=0
    for m in out:
        if m['flags']&16 and len(m['P']) in sizes:
            for q in src:
                if q['flags']&16 and len(q['P'])==len(m['P']) and q['bones']==m['bones'] and len(q['T'])==len(m['T']) and (np.asarray(q['T'])==np.asarray(m['T'])).all():
                    d=np.linalg.norm(q['P']-m['P'],axis=1).max()
                    if .001<d<.06:m['P']=q['P'].copy();m['N']=q['N'].copy();done+=1;print('piece %d takes its shape from suit %d (up to %.0f mm away)'%(m['i'],n,1e3*d));break
    assert done,'no piece to borrow'
    return out
def doax2(path):
    A,R,out=_doax(path);J=records(path);raw={p['i']:p for p in A['parts']}
    for m in out:
        if m['i'] in J and J[m['i']][1] in R:
            r=J[m['i']];a,b=r[0],r[1];rel=np.eye(4);rel[3,:3]=R[b]-R[a];p=raw[m['i']];O=p['binds'][0][1]
            P,N=bend(r,rel,p['pos'],p['nrm']);m['P']=(np.c_[P,np.ones(len(P))]@O)[:,:3]+R[a];m['N']=N@O[:3,:3];m['joint']=(a,b)
    return A,R,borrow(path,out)
if __name__=='__main__':
    path=S+'/s86.dxc';J=records(path)
    A,R,old=_doax(path);_,_,new=doax2(path);raw={p['i']:p for p in A['parts']}
    from collections import Counter
    def rim(m):
        _,inv=np.unique(np.round(m['P'],5),axis=0,return_inverse=True);inv=inv.ravel();C=Counter();E={}
        for t in m['T']:
            for x,y in((0,1),(1,2),(2,0)):
                k=tuple(sorted((inv[t[x]],inv[t[y]])))
                if k[0]!=k[1]:C[k]+=1;E[k]=(t[x],t[y])
        return np.unique([E[k] for k in C if C[k]==1])
    for nm,ms in(('as stored',old),('bent',new)):
        for bones in((5,4),(11,10),(4,30),(10,31),(3,7),(9,13),(18,3),(22,9)):
            sel=[m for m in ms if m['bones']==list(bones)];oth=np.concatenate([m['P'] for m in ms if m['bones']!=list(bones) and set(m['bones'])&(set(bones)|{8,14,30,31})])
            d=np.concatenate([np.sqrt(((m['P'][rim(m)][:,None]-oth[None])**2).sum(2)).min(1) for m in sel])
            print(nm,bones,'joint record' if sel[0]['i'] in J else 'no record','O=I' if np.allclose(raw[sel[0]['i']]['binds'][0][1],np.eye(4),atol=1e-4) else 'O!=I','rim gap mm: median %.1f max %.1f'%(1e3*np.median(d),1e3*d.max()))
