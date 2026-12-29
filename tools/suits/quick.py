# SPDX-License-Identifier: GPL-3.0-or-later
"""quick.py: the slow searches, faster, with exactly the same answers to the last bit.
dist(A,B,reach): each point's distance to the nearest of B; right below reach, and some number >= reach beyond it.
memo(f): answers kept in the folder $MEMO by what went in: colour versions of a suit have the same shape and share them."""
import os,hashlib,pickle,numpy as np
DIR=os.environ.get('MEMO')   # for one shape: thrown away when its colour versions are done
HER=os.environ.get('MEMO_HER',DIR)   # for one fighter: her stances and her skin's pictures
def _feed(h,x):
    if isinstance(x,np.ndarray):h.update(('%s%s'%(x.dtype.str,x.shape)).encode());h.update(np.ascontiguousarray(x).data if x.size else b'')
    elif isinstance(x,(list,tuple)):
        h.update(b'(%d'%len(x))
        for y in x:_feed(h,y)
    elif isinstance(x,dict):
        for k in sorted(x):h.update(str(k).encode());_feed(h,x[k])
    else:h.update(repr(x).encode())
def memo(f,folder=None):
    D=folder or DIR
    if not D:return f
    def g(*a,**k):
        h=hashlib.blake2b(f.__name__.encode(),digest_size=16);_feed(h,a);_feed(h,k);p=os.path.join(D,h.hexdigest())
        try:
            with open(p,'rb') as q:return pickle.load(q)
        except (OSError,EOFError):pass
        r=f(*a,**k);t='%s.%d'%(p,os.getpid())
        with open(t,'wb') as q:pickle.dump(r,q,4)
        os.replace(t,p);return r
    return g
def hers(f):return memo(f,HER)
def cells(P,size=.05):
    g=np.floor(P/size).astype(int);o=np.lexsort(g.T);return np.split(o,np.nonzero((np.diff(g[o],axis=0)!=0).any(1))[0]+1) if len(P) else []
class Box:
    """the points of B inside a box, in their own order, narrowed by slabs so that not every point is looked at each time"""
    def __init__(s,B):s.B=B;s.key=None
    def near(s,lo,hi):
        k=tuple(np.floor(lo[[2,1]]/.05))+tuple(np.ceil(hi[[2,1]]/.05))
        if k!=s.key:
            B=s.B;s.key=k;s.n=np.nonzero((B[:,2]>k[0]*.05-1e-4)&(B[:,2]<k[2]*.05+1e-4)&(B[:,1]>k[1]*.05-1e-4)&(B[:,1]<k[3]*.05+1e-4))[0];s.b=B[s.n]
        return s.n[((s.b>lo)&(s.b<hi)).all(1)]
@memo
def dist(A,B,reach):
    r=np.full(len(A),float(reach)*2,np.result_type(A,B));X=Box(B);far=reach*1.001+1e-6
    for l in cells(A):
        for c in range(0,len(l),150):
            w=l[c:c+150];a=A[w];n=X.near(a.min(0)-far,a.max(0)+far)
            if len(n):r[w]=np.sqrt(((a[:,None]-B[n][None])**2).sum(2).min(1))
    return r
def around(E,F,n,on):
    """for each of the n points in on the sum of F over the points it shares an edge with, added up in the same order as two np.add.at calls
    (0 for the others; columns that are all zero are left out, as their sums are zero too)"""
    F=np.asarray(F)
    if F.dtype!=np.float64:
        a=np.zeros_like(F);np.add.at(a,E[:,0],F[E[:,1]]);np.add.at(a,E[:,1],F[E[:,0]]);return a
    i=np.concatenate([E[:,0],E[:,1]]);j=np.concatenate([E[:,1],E[:,0]]);k=on[i];i=i[k];j=j[k];a=np.zeros_like(F)
    for c in np.nonzero((F!=0).any(0))[0]:a[:,c]=np.bincount(i,F[j,c],n)
    return a
