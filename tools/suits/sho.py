# SPDX-License-Identifier: GPL-3.0-or-later
import numpy as np
ss=lambda x,a,b:(lambda t:t*t*(3-2*t))(np.clip((np.asarray(x,float)-a)/(b-a),0,1))
def names(js):return {j['name']:i for i,j in enumerate(js)}
def weights(P,W,js,G,lo=.095,hi=.265,y0=1.455,y1=1.505,mid=.3):
    """spread the turn from collarbone to upper arm, through the joint that turns 30% with the arm"""
    n=names(js);W=W.copy()
    for s,S in((1,'L'),(-1,'R')):
        sk,ka,wk=n['SAKOTSU_'+S],n['KATA_RT_%s__prot_x0'%S],n['WAKI_%s__slerp_KATA_%s__i30_x0'%(S,S)];kx=abs(G[ka][1][0])
        x=s*P[:,0];w=ss(P[:,1],y0,y1)*ss(x,.07,.10)*(1-ss(x,.27,.30))
        a=ss(x,lo+(kx-.18),hi+(kx-.18));tot=W[:,[sk,ka,wk]].sum(1);T=np.zeros((len(P),3))
        md=max(mid,1e-6);lowr=a<md;T[:,0]=np.where(lowr,1-a/md,0) if mid else 1-a;T[:,2]=np.where(lowr,a/md,(1-a)/(1-md)) if mid else 0;T[:,1]=np.where(lowr,0,(a-md)/(1-md)) if mid else a
        W[:,[sk,ka,wk]]=W[:,[sk,ka,wk]]*(1-w[:,None])+T*(tot*w)[:,None]
    return W
def elbow(P,W,js,xe):
    """the turn at the elbow (at xe) spread as the game's own arms have it: upper arm, the joint that turns half, forearm"""
    n=names(js);W=W.copy()
    for s,S in((1,'L'),(-1,'R')):
        k,h,u=n['KATA_RT_%s__prot_x0'%S],n['HIJI_%s__rot_UDE_%s__z50'%(S,S)],n['UDE_'+S];d=s*P[:,0]-xe;on=(P[:,1]>1.3)&(np.abs(d)<.06);tot=W[on][:,[k,h,u]].sum(1)
        a,b=ss(d[on],-.040,-.010),ss(d[on],-.012,.022);W[np.ix_(on,[k,h,u])]=np.stack([1-a,a*(1-b),a*b],1)*tot[:,None]
    return W
def shape(P,G,js,drop,at,wid):
    q=P.copy();y0=1.500;w=np.exp(-((np.abs(P[:,0])-at)/wid)**2)*np.clip((P[:,1]-y0)/.05,0,1.2);q[:,1]-=drop*w;return q
def frames(CH,n=24,elbow=False,lo=45):
    import pose;from pose import Bank,tracks,fk,deltas,ix,js
    B=Bank(CH);o=[]
    for k in range(len(B.off)-1):
        I=B.info(k)
        if not I or I[3]&0x1bbffff!=0x1bbffff or I[2]&0x10000==0:continue
        try:F=B.frames(k)
        except Exception:continue
        for f in range(0,len(F),12):
            r,p,_=tracks(F[f],I[3]);g=fk(js,r,p,1,2);sp=np.array(g[3][1])-np.array(g[1][1]);sp/=np.linalg.norm(sp);e=[]
            for S in'LR':d=np.array(g[ix['UDE_'+S]][1])-np.array(g[ix['KATA_'+S]][1]);e.append(np.degrees(np.arccos(np.clip(-d@sp/np.linalg.norm(d),-1,1))))
            if elbow:
                e=[]
                for S in'LR':
                    a,b,c=(np.array(g[ix[q+'_'+S]][1]) for q in('KATA','UDE','TE'));e.append(np.degrees(np.arccos(np.clip((b-a)@(c-b)/np.linalg.norm(b-a)/np.linalg.norm(c-b),-1,1))))
                if min(e)>lo and max(e)<155:o.append(g)
            elif max(e)<38:o.append(g)
    r=np.random.RandomState(3);return [deltas(o[i]) for i in r.permutation(len(o))[:n]]
def relax(skin,CH,outer=3,inner=10,elbow=False,mu=.42,wit=14,pit=False,xe=0,lo=45):
    """round the shoulder as it looks with the arms down in the game's own motions"""
    P=np.concatenate([m['P'] for m in skin]);W=np.concatenate([m['WT'] for m in skin]);_,first,iv=np.unique(np.round(P,6),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();T=[];at=0
    for m in skin:T.append(iv[np.asarray(m['T'])+at]);at+=len(m['P'])
    T=np.concatenate(T);p=P[first].copy();w=W[first];x=np.abs(p[:,0]);n=len(p);cnt={}
    mask=ss(p[:,1],1.44,1.485)*ss(x,.07,.095)*(1-ss(x,.26,.30))
    if pit:mask=ss(p[:,1],1.34,1.39)*(1-ss(p[:,1],1.47,1.50))*ss(x,.105,.13)*(1-ss(x,.24,.29))
    if elbow:mask=(p[:,1]>1.30)*(ss(x,xe-.10,xe-.05)*(1-ss(x,xe+.05,xe+.10)) if xe else ss(x,.385,.425)*(1-ss(x,.505,.535)))
    E=set()
    for t in T:
        for a,b in((0,1),(1,2),(2,0)):
            if t[a]!=t[b]:k=(min(t[a],t[b]),max(t[a],t[b]));E.add(k);cnt[k]=cnt.get(k,0)+1
    for (a,b),c in cnt.items():
        if c==1:mask[a]=mask[b]=0
    use=np.nonzero(mask>0)[0];E=np.array([e for e in E if mask[e[0]]>0 or mask[e[1]]>0]);vs=np.unique(E);use=np.intersect1d(use,vs);Fr=frames(CH,elbow=elbow,lo=lo);p0=p.copy()
    def lap(q):
        A=np.zeros((n,3));c=np.zeros(n)
        L=1/(np.linalg.norm(q[E[:,0]]-q[E[:,1]],axis=1)+1e-4)
        for a,b in((0,1),(1,0)):np.add.at(A,E[:,a],q[E[:,b]]*L[:,None]);np.add.at(c,E[:,a],L)
        d=np.zeros((n,3));d[use]=(A[use]/c[use,None]-q[use])*mask[use,None];return d
    L0=1/(np.linalg.norm(p[E[:,0]]-p[E[:,1]],axis=1)+1e-4);w=w.copy()
    for _ in range(wit):   # how the skin follows the bones, evened out over the same area
        A=np.zeros_like(w);c=np.zeros(n)
        for a,b in((0,1),(1,0)):np.add.at(A,E[:,a],w[E[:,b]]*L0[:,None]);np.add.at(c,E[:,a],L0)
        w[use]+=.6*mask[use,None]*(A[use]/c[use,None]-w[use])
    v=w[use];v=np.maximum(v-np.maximum(np.sort(v,1)[:,[-4]],.01),0);w[use]=v/v.sum(1,keepdims=True)
    for _ in range(outer):
        acc=np.zeros((len(use),3))
        for R,t in Fr:
            M=np.einsum('vj,jab->vab',w[vs],R);tt=w[vs]@t;q=np.zeros((n,3));q[vs]=np.einsum('va,vab->vb',p[vs],M)+tt
            for _ in range(inner):q+=.5*lap(q);q-=mu*lap(q)
            k=np.searchsorted(vs,use);acc+=np.linalg.solve(M[k].transpose(0,2,1),(q[use]-tt[k])[...,None])[...,0]
        p[use]=acc/len(Fr)
    mv=np.linalg.norm(p-p0,axis=1);print('armpits' if pit else 'elbows' if elbow else 'shoulders','rounded:',len(use),'points, moved mean %.1f max %.1f mm, frames %d'%(1e3*mv[use].mean(),1e3*mv.max(),len(Fr)))
    q=p[iv];mm=mask[iv];at=0;out=[]
    for m in skin:l=len(m['P']);m['P']=q[at:at+l].copy();m['WT']=w[iv][at:at+l].copy();out.append(mm[at:at+l]);at+=l
    return out
def pit(skin,js,ix,it=70,lo=1.33,hi=1.49,amt=1.):
    """armpit: the side of the ribs stays with the ribs, and the change-over to the arm is gradual"""
    P=np.concatenate([m['P'] for m in skin]);W=np.concatenate([m['WT'] for m in skin]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();T=[];at=0
    for m in skin:T.append(iv[np.asarray(m['T'])+at]);at+=len(m['P'])
    T=np.concatenate(T);p=P[first];w=W[first].copy();x=np.abs(p[:,0]);n=len(p)
    side=ss(x,.085,.115)*(1-ss(x,.17,.20));mask=ss(x,.085,.115)*(1-ss(x,.215,.26))*ss(p[:,1],lo-.05,lo)*(1-ss(p[:,1],hi,hi+.03))
    arm=[i for i,j in enumerate(js) if j['name'].startswith(('MUNE_L','MUNE_R','WAKI_','KATA_','SAKOTSU_'))];k=1-side*(1-ss(p[:,1],lo,hi-.02));mv=w[:,arm]*(1-k)[:,None];w[:,arm]-=mv;w[:,ix['MUNE2']]+=mv.sum(1)
    E=np.unique(np.sort(np.concatenate([T[:,[0,1]],T[:,[1,2]],T[:,[2,0]]]),1),axis=0);E=E[E[:,0]!=E[:,1]];L=1/(np.linalg.norm(p[E[:,0]]-p[E[:,1]],axis=1)+2e-3);u=np.nonzero(mask>0)[0]
    for _ in range(it):
        A=np.zeros_like(w);c=np.zeros(n)
        for a,b in((0,1),(1,0)):np.add.at(A,E[:,a],w[E[:,b]]*L[:,None]);np.add.at(c,E[:,a],L)
        w[u]+=.6*mask[u,None]*(A[u]/np.maximum(c[u,None],1e-9)-w[u])
    v=w[u];v=np.maximum(v-np.maximum(np.sort(v,1)[:,[-4]],.01),0);w[u]=v/v.sum(1,keepdims=True);w/=w.sum(1,keepdims=True);am=(1-(1-amt)*ss(p[:,1],1.385,1.45))[:,None];w=W[first]*(1-am)+w*am;v=np.maximum(w[u]-np.maximum(np.sort(w[u],1)[:,[-4]],.005),0);w[u]=v/v.sum(1,keepdims=True);at=0
    for m in skin:l=len(m['P']);m['WT']=w[iv][at:at+l].copy();at+=l
    print('armpit points evened out',len(u))
def patch(skin,neck,near):
    """fill single missing triangles left in a join"""
    L=skin+[neck];P=np.concatenate([m['P'] for m in L]);at=0;T=[];ow=[]
    for i,m in enumerate(L):T.append(np.asarray(m['T'])+at);ow+=[(i,j) for j in range(len(m['P']))];at+=len(m['P'])
    T=np.concatenate(T);_,iv=np.unique(np.round(P/.0003).astype(int),axis=0,return_inverse=True);iv=iv.ravel();E={}
    for t in iv[T]:
        if len(set(t))==3:
            for a,c in((0,1),(1,2),(2,0)):k=tuple(sorted((t[a],t[c])));E[k]=E.get(k,0)+1
    at_={};[at_.setdefault(v,[]).append(ow[i]) for i,v in enumerate(iv)];O=[k for k,q in E.items() if q==1 and near(P[np.nonzero(iv==k[0])[0][0]])];nb={}
    for a,b in O:nb.setdefault(a,set()).add(b);nb.setdefault(b,set()).add(a)
    done=set()
    for a,b in O:
        for c in nb[a]&nb[b]:
            k=tuple(sorted((a,b,c)))
            if k in done:continue
            done.add(k);pick=[next((o for o in at_[v] if o[0]<len(skin)),None) for v in k]
            if None in pick:print('  hole left',k);continue
            n=pick[0][0];m=skin[n];o=len(m['P'])
            for f in('P','N','UV','WT','vc'):m[f]=np.concatenate([m[f],[skin[i][f][j] for i,j in pick]])
            mt=np.asarray(m['T'])[:200];g=lambda X,N,t:(np.cross(X[t[:,1]]-X[t[:,0]],X[t[:,2]]-X[t[:,0]])*N[t].sum(1)).sum(1);s=np.sign(np.sign(g(m['P'],m['N'],mt)).sum()) or 1
            t=np.array([[o,o+1,o+2]]);t=t if np.sign(g(m['P'],m['N'],t))[0]==s else t[:,::-1];m['T']=np.concatenate([m['T'],t])
            uv=m['UV'][o:o+3]
            if np.ptp(uv,0).max()>.2:m['UV'][o:o+3]=uv[0]
    print('join holes filled',len(done))
@__import__('quick').hers
def poses(CH,n=20,seed=0):
    """the fighter's stance and crouch, then the moves whose neck, shoulders and arms differ most from those already taken"""
    from pose import Bank,tracks,fk,deltas,ix,js
    B=Bank(CH);G=[];F_=[];ST={2:(2,4,7,9),1:(4,9,11),8:(4,9,13,14),6:(7,8,10,11)}.get(CH,(0,))   # her standing stances: Sophitia's list starts with hers, Taki's with lying on the floor
    for k in range(len(B.off)-1):
        I=B.info(k)
        if not I or I[3]&0x1bbffff!=0x1bbffff or I[2]&0x10000==0:continue
        try:F=B.frames(k)
        except Exception:continue
        for f in range(0,len(F),4 if k<2 or k in ST else 24):
            r,p,_=tracks(F[f],I[3]);g=fk(js,r,p,1,2);c=np.array(g[ix['MUNE2']][1]);R=np.array(g[ix['MUNE2']][0]);G.append(g);F_.append(np.concatenate([(np.array(g[ix[q]][1])-c)@R.T for q in('KUBI','ATAMA','KATA_L','KATA_R','UDE_L','UDE_R') if q in ix]+[[9*(k in ST)]]))
    X=np.array(F_);st=[i for i in range(len(X)) if X[i,-1]>0];take=[st[int(q*(len(st)-1))] for q in(0,.33,.66,1)][seed:];assert all(.7<G[i][ix['MUNE2']][1][1]<1.4 for i in take),'the stance is not standing';take+=list(np.random.RandomState(seed+9).permutation(len(X))[:(n-len(take))*2//3]);d=np.sqrt(((X[:,None]-X[take][None])**2).sum(2)).min(1)
    lim=np.random.RandomState(seed).permutation(len(X))[:max(60,len(X)//(1 if seed==0 else 3))]
    while len(take)<n:
        i=lim[np.argmax(d[lim])];take.append(i);d=np.minimum(d,np.sqrt(((X-X[i])**2).sum(1)))
    return [deltas(G[i]) for i in take]
