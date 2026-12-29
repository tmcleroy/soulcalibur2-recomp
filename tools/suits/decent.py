# SPDX-License-Identifier: GPL-3.0-or-later
"""decent.py w_n..: numbers only, no picture: from straight ahead, how much of a 2 cm round about each bust point and of the front of the hips
is behind solid cloth. Below 60 % anywhere: NO (left out, and never drawn).
So is cloth mostly the colour of her skin; Sophitia's 298 is a light suit that covers fully, 44 % of it near her tone"""
import os,sys;W=sys.argv[1:];os.environ['CH']={'t':'2','c':'15','m':'1','x':'8','i':'6'}.get(W[0].split('_')[0],'5');sys.path[:0]=[os.getcwd(),os.getcwd()+'/g']
import pickle,numpy as np
J={'t':(122,123),'c':None,'m':None,'x':None,'i':None}.get(W[0].split('_')[0],(125,126))
if J is None:
    from pose import js,CHESTJ
    J=[i for i,j in enumerate(js) if j['name'].startswith(CHESTJ)]
def first(ms,Q):
    """for each (x,y): z of the nearest solid cloth and of the nearest skin"""
    best={0:np.full(len(Q),-9.),1:np.full(len(Q),-9.)}
    for s,m in ms:
        T=np.asarray(m['T'])
        if not len(T):continue
        p=m['P'][T];k=(p[...,0].min(1)<Q[:,0].max())&(p[...,0].max(1)>Q[:,0].min())&(p[...,1].min(1)<Q[:,1].max())&(p[...,1].max(1)>Q[:,1].min());T=T[k];p=p[k]
        for t,a in zip(T,p):
            u,v=a[1,:2]-a[0,:2],a[2,:2]-a[0,:2];d=u[0]*v[1]-u[1]*v[0]
            if abs(d)<1e-12:continue
            r=Q-a[0,:2];b=(r[:,0]*v[1]-r[:,1]*v[0])/d;c=(u[0]*r[:,1]-u[1]*r[:,0])/d;i=np.nonzero((b>=-1e-6)&(c>=-1e-6)&(b+c<=1+1e-6))[0]
            if not len(i):continue
            z=a[0,2]+b[i]*(a[1,2]-a[0,2])+c[i]*(a[2,2]-a[0,2])
            if s:
                uv=m['UV'][t];q=uv[0]+b[i,None]*(uv[1]-uv[0])+c[i,None]*(uv[2]-uv[0]);h,w=m['tex'].shape[:2];al=m['tex'][(np.floor(q[:,1]*h).astype(int))%h,(np.floor(q[:,0]*w).astype(int))%w,3];al=al/255. if m['tex'].max()>2 else al;i=i[al>.7];z=z[al>.7]
            best[s][i]=np.maximum(best[s][i],z)
    return best[1],best[0]
g=np.stack(np.meshgrid(*[np.linspace(-1,1,13)]*2),-1).reshape(-1,2);g=g[(g**2).sum(1)<=1]*.02
for w in W:
    if os.environ.get('B'):
        b=pickle.load(open(os.environ['B'],'rb'));q=[m for m in b[2]+b[1] if 'WT' in m];su=[m for m in q if m.get('suit')];sk=[m for m in q if not m.get('suit')]
    else:su,so,sk,keep=pickle.load(open('ck/%s.pkl'%w,'rb'))
    ms=[(1,m) for m in su]+[(0,m) for m in sk if 'P' in m];r=[]
    P=np.concatenate([m['P'][np.unique(m['T'])] for s,m in ms if len(m['T'])]);WT=np.concatenate([m['WT'][np.unique(m['T'])] for s,m in ms if len(m['T'])])
    # (the bust points from the body alone, all of it, also what the suit hides: from the suit too, the spot moved with the suit's own weights)
    if any('PF' in m for m in sk):P=np.concatenate([m['PF'] for m in sk if 'PF' in m]);WT=np.concatenate([m['WT'][:len(m['PF'])] for m in sk if 'PF' in m])
    at=[P[(WT[:,j]>.5*WT[:,j].max())] for j in J];at=[p[np.argsort(-p[:,2])[:12]].mean(0)[:2] for p in at]+[np.array([0,.93])]
    for c in at:
        a,b=first(ms,g+c);hit=(a>-9)|(b>-9);r.append(100*((a>-9)&(a>b-.004))[hit].mean())
    sc=[];A=[];C=[]
    for m in su+sk:
        T=np.asarray(m['T'])
        if not len(T) or 'tex' not in m:continue
        p=m['P'][T];y=p[...,1].mean(1);k=(y>1.28)&(y<1.45)&(p[...,2].mean(1)>.05);T=T[k];p=p[k]
        if not len(T):continue
        uv=m['UV'][T].mean(1);h,q=m['tex'].shape[:2];c=m['tex'][(np.floor(uv[:,1]*h).astype(int))%h,(np.floor(uv[:,0]*q).astype(int))%q,:3]
        if any(m is x for x in su):A.append(np.linalg.norm(np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]),axis=1));C.append(c)
        else:sc.append(c)
    A=np.concatenate(A) if A else np.ones(1);C=np.concatenate(C) if C else np.zeros((1,3));tone=100*A[np.abs(C-np.median(np.concatenate(sc),0)).max(1)<30].sum()/A.sum() if sc else 0
    r.append(100-tone)
    print(w,'like skin %.0f %%;'%tone,'solid cloth: %s %%'%' '.join('%.0f'%x for x in r),'yes' if min(r[:-1])>=60 and tone<=50 else 'NO',flush=True)
