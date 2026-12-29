# SPDX-License-Identifier: GPL-3.0-or-later
from restall import *
def solve(ms):
    G=rest_all(ms);un=[i for i in range(NJ) if js[i]['type'] in(4,5,7,9) or js[i]['name'].startswith(CHESTJ+('MOMI','MOMOL','MOMOR','FUKU'))]
    col={b:4*k for k,b in enumerate(un)};A=[];B=[]
    for m in ms:
        if not m['skinned']:continue
        for p,s in zip(m['P'],m['skin']):
            if not any(f.bone in col for f in s) or any(60<=f.bone<86 for f in s):continue
            r=np.zeros(4*len(un));q=np.array(p,float)
            for f in s:
                v=np.r_[f.position,f.weight]
                if f.bone in col:r[col[f.bone]:col[f.bone]+4]+=v
                else:q-=v[:3]@G[f.bone][0]+v[3]*G[f.bone][1]
            A.append(r);B.append(q)
    A,B=np.array(A),np.array(B)
    # a light pull to the records keeps poorly covered joints sane
    X0=np.zeros((A.shape[1],3))
    for b in un:
        if b in G:X0[col[b]:col[b]+3]=G[b][0];X0[col[b]+3]=G[b][1]
    lam=2e-3;X=np.linalg.lstsq(np.r_[A,lam*np.eye(len(X0))],np.r_[B,lam*X0],rcond=None)[0];out={}
    for b in un:
        R,t=X[col[b]:col[b]+3],X[col[b]+3];U,s,V=np.linalg.svd(R);G[b]=(U@V,t);out[b]=(s,t-X0[col[b]+3])
    r=np.abs(A@X-B).max(1);face(ms,G);return G,out,r
def face(ms,G):
    """the face's joints (60-85), all solved together from the head's own points: the records give their places but not how they are turned, and a neck
    lent from another costume hangs on the jaw (Cassandra, Xianghua: right at rest, 11 cm off the chin once the head turned)"""
    rows=[]
    for m in ms:
        if not m['skinned']:continue
        for p,s in zip(m['P'],m['skin']):
            s=[f for f in s if abs(f.weight)>1e-5]
            if any(60<=f.bone<86 for f in s) and all(60<=f.bone<86 or f.bone in G for f in s):rows.append((s,np.array(p,float)))
    un=sorted({f.bone for s,_ in rows for f in s if 60<=f.bone<86})
    if not un:return
    col={b:4*k for k,b in enumerate(un)};A=np.zeros((len(rows),4*len(un)));B=np.zeros((len(rows),3))
    for k,(s,p) in enumerate(rows):
        for f in s:
            v=np.r_[f.position,f.weight]
            if f.bone in col:A[k,col[f.bone]:col[f.bone]+4]+=v
            else:p=p-v[:3]@G[f.bone][0]-v[3]*G[f.bone][1]
        B[k]=p
    H=G[3][0];X0=np.zeros((A.shape[1],3))   # (what the points leave open: turned as the head is)
    for b in un:X0[col[b]:col[b]+3]=H;X0[col[b]+3]=G[b][1] if b in G else G[3][1]
    lam=1e-4;X=np.linalg.lstsq(np.r_[A,lam*np.eye(len(X0))],np.r_[B,lam*X0],rcond=None)[0];o=[]
    for b in un:
        U,s,V=np.linalg.svd(X[col[b]:col[b]+3]);G[b]=(U@V,X[col[b]+3])
        if np.linalg.det(U@V)<0 or abs(s-1).max()>.05:o.append((b,s.round(2).tolist()))
    e=np.array([np.abs(sum(np.array(f.position)@G[f.bone][0]+G[f.bone][1]*f.weight for f in s)-p).max() for s,p in rows]);print('face joints: %d solved from %d points, off %.2f mm at most%s'%(len(un),len(rows),1e3*e.max(),', unsure '+str(o) if o else ''))
if __name__=='__main__':
    nm,J,ms=sc2(5,0);G,o,e=solve(ms);print('residual mm mean',1e3*e.mean(),'max',1e3*e.max())
    for b,(s,d) in o.items():print(nm[b],'scale',s.round(3),'moved mm',(1e3*d).round(1))
    er=[];w=[]
    for m in ms:
        if m['skinned']:
            for p,s in zip(m['P'],m['skin']):
                if any(60<=f.bone<86 for f in s):continue
                er.append(np.abs(sum(np.array(f.position)@G[f.bone][0]+G[f.bone][1]*f.weight for f in s)-p).max());w.append(s)
    er=np.array(er);print('all non-face vertices: mean',1e3*er.mean(),'max',1e3*er.max(),'over 3mm',(er>.003).sum(),'of',len(er),{nm[f.bone] for k in np.argsort(-er)[:20] for f in w[k]})
