# SPDX-License-Identifier: GPL-3.0-or-later
"""smooth the posed skin, then put the body's own shape back on it (delta mush), over the shoulders"""
import numpy as np
ss=lambda x,a,b:(lambda t:t*t*(3-2*t))(np.clip((np.asarray(x,float)-a)/(b-a),0,1))
def topo(P,T):
    _,f,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();t=iv[T];t=t[(t[:,0]!=t[:,1])&(t[:,1]!=t[:,2])&(t[:,0]!=t[:,2])]
    E=np.unique(np.sort(np.concatenate([t[:,[0,1]],t[:,[1,2]],t[:,[2,0]]]),1),axis=0);return f,iv,t,E
def smooth(p,E,L,m,n,k=.5):
    p=p.copy();d=np.bincount(E[:,0],L,len(p))+np.bincount(E[:,1],L,len(p));d=np.maximum(d,1e-9)
    for _ in range(n):
        a=np.zeros_like(p)
        for i in range(3):a[:,i]=np.bincount(E[:,0],L*p[E[:,1],i],len(p))+np.bincount(E[:,1],L*p[E[:,0],i],len(p))
        p+=k*m[:,None]*(a/d[:,None]-p)
    return p
def frames(p,t,nb):
    n=np.zeros_like(p);f=np.cross(p[t[:,1]]-p[t[:,0]],p[t[:,2]]-p[t[:,0]])
    for k in range(3):np.add.at(n,t[:,k],f)
    n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-15;e=p[nb]-p;e-=n*(e*n).sum(1,keepdims=True);e/=np.linalg.norm(e,axis=1,keepdims=True)+1e-15;return np.stack([e,np.cross(n,e),n],1)
class Mush:
    def __init__(s,P,T,mask,n=20):
        s.f,s.iv,s.t,s.E=topo(P,T);p=P[s.f];s.m=mask(p);b=np.bincount(np.sort(np.concatenate([s.t[:,[0,1]],s.t[:,[1,2]],s.t[:,[2,0]]]),1)@[1,len(p)])if 0 else None
        c={}
        for x in s.t:
            for a,b in((0,1),(1,2),(2,0)):k=(min(x[a],x[b]),max(x[a],x[b]));c[k]=c.get(k,0)+1
        for (a,b),q in c.items():
            if q==1:s.m[a]=s.m[b]=0
        s.L=1/(np.linalg.norm(p[s.E[:,0]]-p[s.E[:,1]],axis=1)+.002);s.n=n;s.nb=np.zeros(len(p),int);e2=np.r_[s.E,s.E[:,::-1]];e2=e2[np.argsort(np.linalg.norm(p[e2[:,0]]-p[e2[:,1]],axis=1),kind='stable')]
        for a,b in e2:s.nb[a]=b   # the farthest neighbour: a point's direction taken from one a hair away swings about (teeth in the neck join's slivers)
        q=smooth(p,s.E,s.L,s.m,n);s.d=np.einsum('vij,vj->vi',frames(q,s.t,s.nb),p-q)
    def __call__(s,P):
        p=P[s.f];q=smooth(p,s.E,s.L,s.m,s.n);r=q+np.einsum('vij,vi->vj',frames(q,s.t,s.nb),s.d);r=np.where(s.m[:,None]>0,r,p);return r[s.iv]
def block(body,vid,n=12,rides={},light=False):
    """the game's smoothing block (sc2_straps.c) for these pieces; vid(piece, vertex) is its number in the model"""
    import struct
    skin=[m for m in body if not m['suit']];P=np.concatenate([m['P'] for m in skin]);N=np.concatenate([m['N'] for m in skin]);N=N/(np.linalg.norm(N,axis=1,keepdims=True)+1e-12);T=[];who=[];a=0
    for m in skin:T.append(np.asarray(m['TF'] if 'TF' in m and rides else m['T'])+a);who+=[(m,i) for i in range(len(m['P']))];a+=len(m['P'])
    T=np.concatenate(T);cl=[]
    for m in body:
        if m['suit']:
            v=np.unique(m['T']);v=v[~np.isin(v,m['cord'])] if 'cord' in m else v;v=v[~np.isin(v,list(rides.get(id(m),())))];v=v[~np.isin(v,m['stiff'])] if 'stiff' in m else v;cl.append(m['P'][v])
    cl=np.concatenate(cl);cl=cl[cl[:,1]>1.15];cl=cl if len(cl) else np.array([[0,-9.,0]])
    def mask(p):
        w=ss(p[:,1],1.44,1.50)*(1-ss(p[:,1]-.03*ss(np.abs(p[:,0]),.045,.08),1.51,1.545))*(1-ss(np.abs(p[:,0]),.30,.38));k=np.nonzero(w>0)[0]
        w[k]*=ss(np.array([np.sqrt(((cl-x)**2).sum(1).min()) for x in p[k]]),.008,.04);return w
    M=Mush(P,T,mask,n);used=np.zeros(len(M.f),bool);used[np.unique(M.t)]=1;M.m[~used]=0;p0=P[M.f]
    # (light: the fold at the top of the thighs keeps its place, and only takes its light from the posed skin: a share below 0)
    lit=ss(p0[:,1],.72,.80)*(1-ss(p0[:,1],1.02,1.08))*(np.abs(p0[:,0])<.25)*used*(M.m<=0) if light else 0*M.m;on=(M.m>0)|(lit>.01)
    ed=(M.m>0)[M.E].any(1);tr=on[M.t].any(1);pt=np.unique(np.r_[M.E[ed].ravel(),M.t[tr].ravel(),M.nb[on]]);new=-np.ones(len(on),int);new[pt]=np.arange(len(pt))
    vu=np.unique(T);vs=vu[on[M.iv[vu]]];rep={};[rep.setdefault(M.iv[v],v) for v in vu]
    sh=np.where(M.m>0,M.m,0-lit*(lit>.01));p=P[M.f];fr=frames(smooth(p,M.E,M.L,M.m,n),M.t,M.nb);b=b'XSMOOT01'+struct.pack('<5I4x',len(pt),ed.sum(),tr.sum(),len(vs),n)
    b+=b''.join(struct.pack('<2I4f',vid(*who[rep[i]]),new[M.nb[i]] if on[i] else 0,sh[i],*M.d[i]) for i in pt)
    b+=b''.join(struct.pack('<2If',new[x],new[y],l) for (x,y),l in zip(M.E[ed],M.L[ed]))+new[M.t[tr]].astype('<u4').tobytes()
    b+=b''.join(struct.pack('<2I3f',vid(*who[v]),new[M.iv[v]],*(fr[M.iv[v]]@N[v])) for v in vs);print('live smoothing: %d points, %d edges, %d bytes'%(len(pt),ed.sum(),len(b)));return b
