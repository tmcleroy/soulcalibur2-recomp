# SPDX-License-Identifier: GPL-3.0-or-later
"""snug.py: how a suit lies on the skin. nearest(P,V,T) -> triangle, weights, point; heights along the skin's normal."""
import os,numpy as np,quick
def tri_pt(p,a,b,c):
    """closest point of triangles to points (rows matched) -> barycentric weights (Ericson)"""
    ab,ac,ap=b-a,c-a,p-a;D=lambda u,v:(u*v).sum(-1);d1,d2=D(ab,ap),D(ac,ap);bp=p-b;d3,d4=D(ab,bp),D(ac,bp);cp=p-c;d5,d6=D(ab,cp),D(ac,cp)
    va,vb,vc=d3*d6-d5*d4,d5*d2-d1*d6,d1*d4-d3*d2;e=1e-18;den=va+vb+vc;den=np.where(np.abs(den)<e,e,den);v,w=vb/den,vc/den
    dv=lambda x,y:x/np.where(np.abs(y)<e,e,y)
    k=(va<=0)&(d4-d3>=0)&(d5-d6>=0);t=dv(d4-d3,(d4-d3)+(d5-d6));v,w=np.where(k,1-t,v),np.where(k,t,w)
    k=(vb<=0)&(d2>=0)&(d6<=0);t=dv(d2,d2-d6);v,w=np.where(k,0,v),np.where(k,t,w)
    k=(vc<=0)&(d1>=0)&(d3<=0);t=dv(d1,d1-d3);v,w=np.where(k,t,v),np.where(k,0,w)
    k=(d6>=0)&(d5<=d6);v,w=np.where(k,0,v),np.where(k,1,w);k=(d3>=0)&(d4<=d3);v,w=np.where(k,1,v),np.where(k,0,w);k=(d1<=0)&(d2<=0);v,w=np.where(k,0,v),np.where(k,0,w)
    return np.stack([1-v-w,v,w],-1)
def near_tris(P,V,T,K,reach=.07):
    """the K nearest triangles of each point (by corners, edge middles and centres), looking only at skin close by"""
    A,B,C=V[T[:,0]],V[T[:,1]],V[T[:,2]];pts=np.concatenate([(A+B+C)/3,A,B,C,(A+B)/2,(B+C)/2,(C+A)/2]).astype('f4');Q=P.astype('f4');k=np.empty((len(P),K),int);g=np.floor(P/.05).astype(int);o=np.lexsort(g.T)
    cut=np.nonzero((np.diff(g[o],axis=0)!=0).any(1))[0]+1;X=quick.Box(pts)
    for l in np.split(o,cut):
        for c in range(0,len(l),300):
            w=l[c:c+300];x=Q[w];n=X.near(x.min(0)-reach,x.max(0)+reach)
            if len(n)<=K:n=np.arange(len(pts))
            y=pts[n];d=(x*x).sum(1)[:,None]+(y*y).sum(1)[None]-2*x@y.T;j=np.argpartition(d,K,1)[:,:K];far=np.take_along_axis(d,j,1).max(1)
            if far.max()>reach**2 and len(n)<len(pts):n=np.arange(len(pts));d=(x*x).sum(1)[:,None]+(pts*pts).sum(1)[None]-2*x@pts.T;j=np.argpartition(d,K,1)[:,:K]
            k[w]=n[j]
    return k%len(T)
@quick.memo
def nearest(P,V,T,K=40,cand=None):
    A,B,C=V[T[:,0]],V[T[:,1]],V[T[:,2]]
    k=near_tris(P,V,T,K) if cand is None else cand;K=k.shape[1]
    p=np.repeat(P[:,None],K,1);b=tri_pt(p,A[k],B[k],C[k]);q=b[...,[0]]*A[k]+b[...,[1]]*B[k]+b[...,[2]]*C[k];i=((q-p)**2).sum(-1).argmin(1);r=np.arange(len(P));return k[r,i],b[r,i],q[r,i]
def join(ms,*f):
    T=[];n=0
    for m in ms:T.append(m['T']+n);n+=len(m['P'])
    return [np.concatenate([m[x] for m in ms]) for x in f]+[np.concatenate(T)]
def heights(suit,skin):
    P,=[np.concatenate([m['P'] for m in suit])];V,N,T=join(skin,'P','N');t,b,q=nearest(P,V,T);n=(b[...,None]*N[T[t]]).sum(1);n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-12
    d=P-q;return np.linalg.norm(d,axis=1)*np.sign((d*n).sum(1)),q,P
def close(U,us,free,r):
    """pairs of the points us nearer than r, one of them free"""
    c=np.floor(U[us]/r).astype(int);cell={}
    for i,q in zip(us,map(tuple,c)):cell.setdefault(q,[]).append(i)
    o=[]
    for i,q in zip(us,map(tuple,c)):
        if not free[i]:continue
        n=np.array([j for a in(-1,0,1) for b in(-1,0,1) for d in(-1,0,1) for j in cell.get((q[0]+a,q[1]+b,q[2]+d),())]);n=n[(np.linalg.norm(U[n]-U[i],axis=1)<r)&(n!=i)];o+=[(min(i,j),max(i,j)) for j in n]
    return np.array(sorted(set(o)),int).reshape(-1,2)
def lay(suit,src_suit,src_skin,shaped,final,cap,scale=1.1,far=.012,clear=.008,least=.0012):
    """put every suit point back where it lay on the source body: same place on the skin, same height, the skin's own weights.
    src_suit/src_skin: (P,N,T) of the body as its game has it; shaped: that skin's points after every reshaping (same order); final: finished surface (P,N,T,WT)"""
    V,N,T=src_skin;P=src_suit;uq,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first]
    unit=lambda n:n/(np.linalg.norm(n,axis=1,keepdims=True)+1e-12)
    t,b,q=nearest(U,V,T);n=unit((b[...,None]*N[T[t]]).sum(1));d=U-q;r=np.linalg.norm(d,axis=1);h=r*np.where((d*n).sum(1)<0,-1,1)
    c=(b[...,None]*shaped[T[t]]).sum(1);FV,FN,FT,FW=final;ft,fb,fq=nearest(c,FV,FT);fn=unit((fb[...,None]*FN[FT[ft]]).sum(1))
    X=fq+fn*np.maximum(h*scale,np.where(h>-.0015,least,-1))[:,None]
    # stretches that hang clear of the skin (a string from the neck to a cup) follow their fixed ends
    ST=np.concatenate([m['T']+o for m,o in zip(suit,np.cumsum([0]+[len(m['P']) for m in suit]))]);cur=np.concatenate([m['P'] for m in suit])[first];D=X-cur
    E=iv[ST];E=np.unique(np.sort(np.concatenate([E[:,[0,1]],E[:,[1,2]],E[:,[2,0]]]),1),axis=0);E=E[E[:,0]!=E[:,1]]
    tr=iv[ST];e_=U[tr][:,[1,2,0]]-U[tr];l_=np.linalg.norm(e_,axis=2);w_=np.linalg.norm(np.cross(e_[:,0],e_[:,1]),axis=1)/(l_.max(1)+1e-9);wide=np.zeros(len(U),bool);wide[tr[w_>.006].ravel()]=1;string=~wide
    free=(r>far)|(string&(r>clear));deg=np.zeros(len(U));np.add.at(deg,E.ravel(),1);D[free]=D[~free].mean(0) if (~free).any() else 0
    for _ in range(300):
        a=quick.around(E,D,len(D),free);D[free]=(a/np.maximum(deg,1)[:,None])[free]
    def even(F,on,n):   # along the cloth, points 'on' take their neighbours' mean
        on=on&(deg>0)   # a point no triangle uses has no neighbours: averaging took its weights to nothing, and 0/0 spread through the suit (Gruagach)
        for _ in range(n):
            a=quick.around(E,F,len(F),on);F[on]=(.3*F+.7*a/np.maximum(deg,1)[:,None])[on]
        return F
    D=even(D,string,int(os.environ.get('EVD','4')));X=cur+D
    # cloth between its points must not dip under the skin where it didn't on the source body
    ba=np.array([(i,j,4-i-j) for i in range(5) for j in range(5-i)])/4.;TT=iv[ST];TT=TT[(TT[:,0]!=TT[:,1])&(TT[:,1]!=TT[:,2])&(TT[:,0]!=TT[:,2])]
    def under(Y,VV,NN,FF):
        p=np.einsum('kc,tcx->tkx',ba,Y[TT]).reshape(-1,3);t_,b_,q_=nearest(p,VV,FF,24);n_=unit((b_[...,None]*NN[FF[t_]]).sum(1));return ((p-q_)*n_).sum(1),n_
    src,_=under(U,V,N,T);near=np.abs(src)<.03;lifted=0
    for it in range(6):
        g,gn=under(X,FV,FN,FT);want=np.minimum(np.maximum(src,0)*scale,.0008);k=near&(src>-.003)&(g<want-.0002)&(g>-.03)
        if it==0:first_bad=int(k.sum())
        if not k.any():break
        i=np.nonzero(k)[0];tri=TT[i//len(ba)];wt=ba[i%len(ba)];push=(want-g)[i];best=np.zeros(len(X));vec=np.zeros_like(X)
        for c in range(3):
            v=tri[:,c];a_=push*(wt[:,c]>.2);o=np.argsort(a_);up=a_[o]>best[v[o]];vv=v[o][up];best[vv]=a_[o][up];vec[vv]=gn[i][o][up]
        X=X+vec*best[:,None]
    print('  cloth under the skin: %d of %d samples, left %d'%(first_bad,len(src),int(k.sum())))
    # weights of the free stretches from where they are now
    a=0;W=(fb[...,None]*FW[FT[ft]]).sum(1)
    if free.any() and (~free).any():
        # cloth that hangs clear starts with the joints of the held cloth nearest it. From the average of the whole suit, bottoms and all, a piece sharing
        # no point with the rest (a bow, a trim, a panel) stayed there and followed the hips, 15 cm off in a kick; long ones never got rid of it either
        lab=np.arange(len(U))
        while True:
            q_=lab.copy();np.minimum.at(q_,E[:,0],lab[E[:,1]]);np.minimum.at(q_,E[:,1],lab[E[:,0]]);q_=q_[q_]
            if (q_==lab).all():break
            lab=q_
        i=np.nonzero(free)[0];hold=np.nonzero(~free&(deg>0))[0];z=W[~free].mean(0)
        if len(hold)>8:
            near_=[]
            for c in np.array_split(i,len(i)//2000+1):
                d=((U[c][:,None]-U[hold][None])**2).sum(2);k=np.argpartition(d,8,axis=1)[:,:8];g=1/(np.take_along_axis(d,k,1)+.003**2)**2;g/=g.sum(1,keepdims=True);near_.append(np.einsum('vk,vkj->vj',g,W[hold[k]]))
            W[i]=np.concatenate(near_);held=np.zeros(len(U),bool);held[lab[~free]]=1;n_=0
            for l in np.unique(lab[i]):
                v=i[lab[i]==l]
                if not held[l] and deg[v].any():
                    n_+=1
                    if np.ptp(U[v],axis=0).max()<.06:W[v]=W[v].mean(0)   # (a small one keeps its shape)
            if n_:print('  loose pieces that go with the cloth nearest them:',n_)
        else:W[i]=z
        # and what touches without sharing points (a strap's end on a cup) is one cloth for this: such a strap went with the hips up to its very end
        us=np.nonzero(deg>0)[0];pr=close(U,us,free,.004);pr=pr[(lab[pr[:,0]]!=lab[pr[:,1]])&(free[pr[:,0]]|free[pr[:,1]])]
        E0,deg0=E,deg
        if len(pr):E=np.concatenate([E,pr]);deg=np.zeros(len(U));np.add.at(deg,E.ravel(),1);print('  touching without shared points: %d places'%len(pr))
        W=even(W,free,400);E,deg=E0,deg0
    W=cap(even(W,string,int(os.environ.get('EVW','2'))))
    # trim sewn on cloth (not lying on skin) goes with that cloth
    big=tr[(~string[tr]).all(1)&(w_>1e-6)];si=np.nonzero(string)[0]
    if len(big)>50 and len(si):
        ct,cb,cq=nearest(U[si],U,big);off=U[si]-cq;cd=np.linalg.norm(off,axis=1);on=(cd<.004)&(cd<.7*r[si])&(r[si]>.004);si,ct,cb,off=si[on],ct[on],cb[on],off[on]
        X[si]=(cb[...,None]*X[big[ct]]).sum(1)+off*scale;W[si]=cap((cb[...,None]*W[big[ct]]).sum(1));print('  trim points riding on cloth:',len(si))
    for m in suit:k=iv[a:a+len(m['P'])];m['P']=X[k].copy();m['WT']=W[k].copy();a+=len(k)
    print('suit laid on the skin:',len(U),'points,',free.sum(),'hanging clear; moved median %.1f, most %.1f mm'%(1e3*np.median(np.linalg.norm(D,axis=1)),1e3*np.linalg.norm(D,axis=1).max()))
def split_strings(ms,long=.024,thin=.006,passes=2):
    """cut long thin pieces of cloth (strings, straps) finer, so each short length can follow the skin under it"""
    for _ in range(passes):
        P=np.concatenate([m['P'] for m in ms]);_,iv=np.unique(np.round(P,5),axis=0,return_inverse=True);iv=iv.ravel();mark=set();a=0;off=[]
        for m in ms:
            off.append(a);T=np.asarray(m['T']);X=m['P'][T];e=np.stack([X[:,1]-X[:,0],X[:,2]-X[:,1],X[:,0]-X[:,2]],1);l=np.linalg.norm(e,axis=2);w=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1)/(l.max(1)+1e-9);g=iv[T+a]
            for i,k in np.argwhere((l>long)&(w<thin)[:,None]):mark.add(tuple(sorted((g[i,k],g[i,(k+1)%3]))))
            a+=len(m['P'])
        if not mark:break
        for m,o in zip(ms,off):
            n0=len(m['P']);new={};pairs=[];T2=[]
            def mid(x,y):
                k=(min(x,y),max(x,y))
                if k not in new:new[k]=n0+len(pairs);pairs.append(k)
                return new[k]
            for t in np.asarray(m['T']).tolist():
                s=[tuple(sorted((iv[o+t[k]],iv[o+t[(k+1)%3]]))) in mark for k in range(3)];c=sum(s)
                if c==0:T2.append(t);continue
                if c==3:x,y,z=t;p,q,r=mid(x,y),mid(y,z),mid(z,x);T2+=[[x,p,r],[p,y,q],[r,q,z],[p,q,r]];continue
                k=s.index(True) if c==1 else (s.index(False)+1)%3;x,y,z=t[k],t[(k+1)%3],t[(k+2)%3];p=mid(x,y)
                if c==1:T2+=[[x,p,z],[p,y,z]]
                else:q=mid(y,z);T2+=[[x,p,z],[p,q,z],[p,y,q]]
            if pairs:
                pr=np.array(pairs)
                for f,v in list(m.items()):
                    if isinstance(v,np.ndarray) and v.ndim==2 and len(v)==n0 and f!='T' and v.dtype.kind=='f':
                        q=(v[pr[:,0]]+v[pr[:,1]])/2
                        if f in('N','SN'):q/=np.linalg.norm(q,axis=1,keepdims=True)+1e-12
                        m[f]=np.concatenate([v,q])
                m['T']=np.array(T2)
    print('strings cut finer: suit now',sum(len(m['P']) for m in ms),'points')
def pose_lift(suit,skin,frames,posed,most=.0045,rounds=2,want=.0004,band=None):
    """strings that would sink into the skin in the fighter's own moves are lifted by what they need, at most `most`"""
    P,T=join(suit,'P');W=np.concatenate([m['WT'] for m in suit]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first].copy();UW=W[first];G=iv[T]
    e=U[G][:,[1,2,0]]-U[G];l=np.linalg.norm(e,axis=2);w=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1)/(l.max(1)+1e-9);wide=np.zeros(len(U),bool);wide[G[w>.0068].ravel()]=1
    cloth=G[wide[G].all(1)&(l.min(1)>1e-6)];G=G[(~wide[G]).any(1)&(l.min(1)>1e-6)];st=np.unique(G);sewn=np.zeros(len(U),bool)
    if len(st) and len(cloth)>30:sewn[st]=np.linalg.norm(nearest(U[st],U,cloth,30)[2]-U[st],axis=1)<.004   # a trim stays on its cloth
    if band is not None and len(band):sewn|=np.array([(np.abs(band-p).max(1)<2e-5).any() for p in U])
    if not len(G):return
    V,N,F=join(skin,'P','N');SW=np.concatenate([m['WT'] for m in skin]);S_=U[st];c=V[F].mean(1);near=np.concatenate([(((c[i:i+400,None]-S_[None])**2).sum(2).min(1)<.045**2) for i in range(0,len(c),400)]);F=F[near];k,F=np.unique(F,return_inverse=True);F=F.reshape(-1,3);V,N,SW=V[k],N[k],SW[k]
    ba=np.array([(i,j,3-i-j) for i in range(4) for j in range(4-i)])/3.;E=np.unique(np.sort(np.concatenate([G[:,[0,1]],G[:,[1,2]],G[:,[2,0]]]),1),axis=0)
    def gap(X,f):
        A,=posed([dict(P=X,N=X*0,WT=UW)],f),;B=posed([dict(P=V,N=N,WT=SW)],f)[0] if f is not None else None
        p=np.einsum('kc,tcx->tkx',ba,A[0]['P'][G]).reshape(-1,3);t,b,q=nearest(p,B['P'],F,cand=CAND);n=(b[...,None]*B['N'][F[t]]).sum(1);n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-12;return ((p-q)*n).sum(1),n
    p=np.einsum('kc,tcx->tkx',ba,U[G]).reshape(-1,3);CAND=near_tris(p,V,F,120);t,b,q=nearest(p,V,F,cand=CAND);n0=(b[...,None]*N[F[t]]).sum(1);n0/=np.linalg.norm(n0,axis=1,keepdims=True)+1e-12;ok=(((p-q)*n0).sum(1)>0)
    vn=np.zeros_like(U)
    for c_ in range(3):np.add.at(vn,np.repeat(G[:,c_],len(ba)),n0)
    vn/=np.linalg.norm(vn,axis=1,keepdims=True)+1e-12;lift=np.zeros(len(U));tri=np.repeat(G,len(ba),0);wt=np.tile(ba,(len(G),1));cnt=[]
    for r in range(rounds+1):
        need=np.zeros(len(U));bad=0
        for f in frames:
            g,_=gap(U+vn*lift[:,None],f);k=ok&(g<want*.3)&(g>-.02);bad+=(ok&(g<-.0004)&(g>-.02)).mean()
            for c_ in range(3):np.maximum.at(need,tri[k,c_],(want-g[k])*(wt[k,c_]>.3))
        cnt.append(100*bad/len(frames))
        if r==rounds:break
        need=np.minimum(lift+need,most)
        for _ in range(3):   # shared with the neighbours, so the string stays even
            a=need.copy();np.maximum.at(a,E[:,0],need[E[:,1]]*.8);np.maximum.at(a,E[:,1],need[E[:,0]]*.8);need=a
        lift=np.where(wide|sewn,0,np.minimum(need,most))
    U=U+vn*lift[:,None];a=0
    for m in suit:m['P']=U[iv[a:a+len(m['P'])]].copy();a+=len(m['P'])
    print('strings sinking in moves: %s %% ; lifted mean %.1f most %.1f mm'%(' > '.join('%.1f'%c for c in cnt),1e3*lift[st].mean(),1e3*lift.max()))
def taut(suit,skin,frames,least=float(os.environ.get('LEAST','.0012')),cell=.010,pulls=60,smooth=.02,along=float(os.environ.get('ALONG','.3')),quiet=False,src=None):
    """strings as real ones: in each pose the string is pulled straight between its ends over the skin, then one set of joint weights
    (at most three a point) and a place at rest are fitted to all those poses together"""
    P,T=join(suit,'P');WT=np.concatenate([m['WT'] for m in suit]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first].copy();UW=WT[first].copy();G=iv[T]
    e=U[G][:,[1,2,0]]-U[G];l=np.linalg.norm(e,axis=2);w=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1)/(l.max(1)+1e-9);wide=np.zeros(len(U),bool);wide[G[w>.0068].ravel()]=1
    E=np.unique(np.sort(np.concatenate([G[:,[0,1]],G[:,[1,2]],G[:,[2,0]]]),1),axis=0);E=E[E[:,0]!=E[:,1]];st=np.unique(E);st=st[~wide[st]]
    if src is not None:   # a few broad triangles in a string (a twist, a knot) don't make it cloth
        we=E[wide[E].all(1)];lab=np.arange(len(U))
        while 1:
            q=lab.copy();np.minimum.at(q,we[:,0],lab[we[:,1]]);np.minimum.at(q,we[:,1],lab[we[:,0]])
            if (q==lab).all():break
            lab=q
        for c_ in np.unique(lab[wide]):
            q=np.nonzero(wide&(lab==c_))[0]
            if len(q)<16 and np.ptp(U[q],0).max()<.05:wide[q]=0
        st=np.unique(E);st=st[~wide[st]]
    if len(st)<6:return
    nb={}
    for a,b in E:nb.setdefault(a,[]).append(b);nb.setdefault(b,[]).append(a)
    import heapq
    S=set(st.tolist())
    def walk(s):
        D={s:0.};h=[(0.,s)]
        while h:
            d,a=heapq.heappop(h)
            if d>D[a]:continue
            for b in nb[a]:
                if b in S:
                    q=d+np.linalg.norm(U[a]-U[b])
                    if q<D.get(b,9):D[b]=q;heapq.heappush(h,(q,b))
        return D
    big=G[(wide[G]).all(1)&(w>1e-6)];comps=[];left=set(S)
    near_c=lambda q:(lambda t:np.linalg.norm(t[2]-q,axis=1))(nearest(q,U,big,min(20,len(big)-1))) if len(big)>30 else np.full(len(q),9.)
    while left:
        D=walk(next(iter(left)));D=walk(max(D,key=D.get));left-=set(D);vs=np.array(sorted(D,key=D.get));long_=max(D.values());cl=near_c(U[vs]);touch=np.mean([any(wide[b] for b in nb[v]) for v in vs])
        if long_>.05 and (cl<.005).mean()<.5 and touch<.35:comps.append((D,vs))   # else trim on the cloth, or a cup's own edge
    node=np.full(len(U),-1);n=0
    for D,vs in comps:
        cut=[[vs[0]]]
        for v in vs[1:]:
            if D[v]-D[cut[-1][-1]]>.0045 or D[v]-D[cut[-1][0]]>.009:cut.append([])
            cut[-1].append(v)
        for q in cut:
            q=set(q)
            while q:   # each touching bit of the slice is one ring of the string
                ring=[q.pop()];i=0
                while i<len(ring):
                    for b in list(q):
                        if b in nb[ring[i]] and np.linalg.norm(U[b]-U[ring[i]])<.011 or np.linalg.norm(U[b]-U[ring[i]])<.007:q.discard(b);ring.append(b)
                    i+=1
                node[ring]=n;n+=1
    st=st[node[st]>=0]
    if n<6:return
    c0=np.zeros((n,3));k0=np.bincount(node[st],minlength=n);np.add.at(c0,node[st],U[st]);c0/=k0[:,None]
    for i in np.nonzero(k0<3)[0]:   # a stray point goes with the ring beside it
        d=np.linalg.norm(c0-c0[i],axis=1);d[k0<3]=9;j=d.argmin()
        if d[j]<.02:node[node==i]=j
    # a flat string's slice cut in two halves side by side (both linked to the slice before and the one after) is one slice
    for _ in range(40):
        c0=np.zeros((n,3));k0=np.bincount(node[st],minlength=n);np.add.at(c0,node[st],U[st]);c0/=np.maximum(k0,1)[:,None];a_,b_=node[E[:,0]],node[E[:,1]];o=(a_>=0)&(b_>=0)&(a_!=b_);LK=np.zeros((n,n),bool);LK[a_[o],b_[o]]=LK[b_[o],a_[o]]=1
        ij=np.argwhere(np.triu(LK));dd=np.linalg.norm(c0[ij[:,0]]-c0[ij[:,1]],axis=1) if len(ij) else np.zeros(0);done=True
        for z in np.argsort(dd):
            if dd[z]>.0105:break
            i,j=ij[z];q=np.nonzero(LK[i]&LK[j])[0]
            if len(q)<2:continue
            u=c0[q]-(c0[i]+c0[j])/2;u/=np.linalg.norm(u,axis=1,keepdims=True)+1e-12;x=(c0[i]-c0[j])/(dd[z]+1e-12);g=u@u.T
            if g.min()<-.7 and np.abs(u[list(np.unravel_index(g.argmin(),g.shape))]@x).max()<.6:node[node==j]=i;done=False;break
        if done:break
    k,q=np.unique(node[st],return_inverse=True);node[st]=q;n=len(k)
    big=G[(node[G]<0).all(1)&(w>1e-6)]   # all the rest is cloth: cups, bands, knots
    fixed=sorted({b for a in st for b in nb[a] if node[b]<0});m=n+len(fixed);fx={b:n+i for i,b in enumerate(fixed)};L=np.zeros((m,m))
    for a,b in E:
        x,y=(fx.get(q,-1) if q in fx else node[q] for q in(a,b))
        if x>=0 and y>=0 and x!=y:L[x,y]=L[y,x]=1
    C=np.zeros((n,3));cn=np.bincount(node[st],minlength=n);np.add.at(C,node[st],U[st]);C/=cn[:,None];CW=np.zeros((n,UW.shape[1]));np.add.at(CW,node[st],UW[st]);CW/=cn[:,None]
    dg=(L[:n]>0).sum(1);cc=near_c(C);tie=np.zeros(n,bool)
    for i in np.nonzero(dg<=1)[0]:   # an end that only touches: another string's end, or the cloth it is sewn to
        d=np.linalg.norm(C-C[i],axis=1);d[i]=9;d[L[i,:n]>0]=9;j=d.argmin()
        if d[j]<.012:L[i,j]=L[j,i]=1
        elif cc[i]<.008:tie[i]=1
    tie|=cc<.0035
    if tie.any():tt_,tb_,_=nearest(C[tie],U,big,20);CW[tie]=(tb_[...,None]*UW[big[tt_]]).sum(1)
    ln=np.array([[np.linalg.norm((C[i] if i<n else U[fixed[i-n]])-(C[j] if j<n else U[fixed[j-n]])) if L[i,j] else 0 for j in range(m)] for i in range(m)]);K=np.where(L>0,1/np.maximum(ln,.002),0);deg=(L[:n]>0).sum(1);K=K/np.maximum(K.sum(1,keepdims=True),1e-9);move=(deg>=2)&~tie
    V,N,F=join(skin,'P','N');SW=np.concatenate([q['WT'] for q in skin]);c=V[F].mean(1);d2=np.min([((c-q)**2).sum(1) for q in C],0);F=F[d2<.05**2];k,F=np.unique(F,return_inverse=True);F=F.reshape(-1,3);V,N,SW=V[k],N[k],SW[k]
    unit=lambda q:q/(np.linalg.norm(q,axis=1,keepdims=True)+1e-12)
    def high(X,VV,NN):
        t,b,q=nearest(X,VV,F,30);nn=unit((b[...,None]*NN[F[t]]).sum(1));return ((X-q)*nn).sum(1),nn
    def pose(X,W,D):R=np.einsum('vj,jab->vab',W,D[0]);return np.einsum('va,vab->vb',X,R)+W@D[1]
    def posen(X,W,D):return unit(np.einsum('va,vab->vb',X,np.einsum('vj,jab->vab',W,D[0])))
    h0,_=high(C,V,N);need=np.clip(h0,least,.004)+.0008;tg=[];FP=U[fixed];FW=UW[fixed]
    sk=[(pose(V,SW,D),posen(N,SW,D)) for D in frames]
    def tight(k,X,over,pulls):
        D=frames[k];SV,SN=sk[k];Y=pose(FP,FW,D) if len(fixed) else np.zeros((0,3));need_=need+over
        for it in range(pulls):
            A=K[:n]@np.concatenate([X,Y]);X=np.where(move[:,None],X+.8*(A-X),X)
            if it%3==2 or it>=pulls-3:
                h,nn=high(X,SV,SN);p=np.where((h<need_)&(h>-.04),need_-h,0);X=X+nn*p[:,None]
        return X
    if src is not None:return ride(locals())
    tg=[tight(k,pose(C,CW,D),0,pulls) for k,D in enumerate(frames)];over=np.zeros((len(frames),n))
    X=np.array(tg);f=len(frames);gentle='GENTLE' in os.environ;along=0. if gentle else along;wf=np.ones(f);wf[:4]=4. if gentle else 10.   # her stance counts most
    J=np.nonzero(np.concatenate([CW,FW,SW]).max(0)>.05)[0];R=np.array([D[0][J] for D in frames]);t=np.array([D[1][J] for D in frames]);W=CW[:,J].copy();W/=W.sum(1,keepdims=True)+1e-12;p=C.copy();Lap=np.eye(n)*0
    Kn=np.where(L[:n,:n]>0,1.,0);Kf=L[:n,n:];FWJ=FW[:,J];dn=Kn.sum(1)+Kf.sum(1);lam=smooth**2*f
    even=lambda q:.5*q+.5*(Kn@q)/np.maximum(Kn.sum(1),1)
    best=None;C0=C.copy()
    for again in range(1 if gentle else 6):   # where the fitted string still goes under the skin, aim that much higher and fit again
        for rnd in range(6 if again==0 else 3):
            Q=np.einsum('na,fjab->nfjb',p,R)+t[None]   # node, pose, joint, xyz
            A=np.einsum('nfjb,f,nfkb->njk',Q-X.transpose(1,0,2)[:,:,None],wf,Q-X.transpose(1,0,2)[:,:,None]);s=np.trace(A,axis1=1,axis2=2)[:,None,None]
            A=A+np.eye(len(J))*(lam*dn[:,None,None]*.05+1e-9);step=1/np.linalg.eigvalsh(A)[:,-1]
            for _ in range(250):   # weights >= 0 with sum 1, even along the string
                g=np.einsum('njk,nk->nj',A,W)+lam*.05*(-(Kn@W)-(Kf@FWJ if len(fixed) else 0));y=W-step[:,None]*g;z=-np.sort(-y,1);cs=(np.cumsum(z,1)-1)/np.arange(1,len(J)+1);r=(z>cs).sum(1)-1;W=np.maximum(y-cs[np.arange(n),r][:,None],0)
            cp=np.maximum(W-np.sort(W,1)[:,[-4]],0) if len(J)>3 else W;Wc=cp/(cp.sum(1,keepdims=True)+1e-12)
            M=np.einsum('nj,fjab->nfab',Wc,R);tt=np.einsum('nj,fjb->nfb',Wc,t);B=X.transpose(1,0,2)-tt   # p M = B
            mu=.5;ms=along*wf.sum()*.1;H=np.einsum('nfab,f,nfcb->nac',M,wf,M)+(mu+ms)*np.eye(3);rhs=np.einsum('nfab,f,nfb->na',M,wf,B)+mu*C
            for _ in range(12):dl=np.where(tie[:,None],0,p-C);p=np.linalg.solve(H,(rhs+ms*(C+(Kn@dl)/np.maximum(Kn.sum(1),1)[:,None]))[...,None])[...,0]
        CN=np.zeros((n,UW.shape[1]));CN[:,J]=Wc;CN[tie]=CW[tie];q=p.copy();q[tie]=C[tie];worst=np.zeros((f,n))
        for k,(D,(SV,SN)) in enumerate(zip(frames,sk)):
            Y=pose(q,CN,D);h,nn=high(Y,SV,SN);v=np.where((h<need)&(h>-.03)&~tie,need-h,0);worst[k]=np.where((h<.0003)&(h>-.03)&~tie,.001-h,0);u=v.copy()
            for _ in range(5):u=np.maximum(even(u),v*.8)
            over[k]=np.minimum(over[k]+u,.009);X[k]=tight(k,X[k],over[k],15)
        L2=Kn.sum(1)==2;bent=sum(w_*np.linalg.norm((Kn@Y_)[L2]/2-Y_[L2],axis=1).sum() for w_,Y_ in ((wf[k],pose(q,CN,frames[k])) for k in range(4)));cost=(wf[:,None]*worst).sum()+.15*bent
        if best is None or cost<best[0]:best=(cost,q,Wc.copy(),worst)
    cost,p,Wc,worst=best
    CN=np.zeros((n,UW.shape[1]));CN[:,J]=Wc;CN[tie]=CW[tie];p=p.copy();p[tie]=C[tie]
    CN=np.zeros((n,UW.shape[1]));CN[:,J]=Wc;CN[tie]=CW[tie];p[tie]=C[tie]
    def score(p,W):
        lo=[];bend=[]
        for D,(SV,SN) in zip(frames,sk):
            Y=pose(p,W,D);h,_=high(Y,SV,SN);lo.append((h<0)&(h>-.03));q=np.nonzero(Kn.sum(1)==2)[0];ab=np.array([np.nonzero(Kn[i])[0] for i in q])
            if len(q):u,v=unit(Y[q]-Y[ab[:,0]]),unit(Y[ab[:,1]]-Y[q]);bend.append(np.degrees(np.arccos(np.clip((u*v).sum(1),-1,1))))
        return 100*np.mean(lo),np.percentile(np.concatenate(bend),95) if bend else 0
    a,b=score(C,CW),score(p,CN)
    if not quiet:print('strings: %d of them, %d rings, %d poses; under the skin %.1f > %.1f %%; sharp bends (95%%) %.0f > %.0f degrees; fit %.1f mm'%(len(comps),n,f,a[0],b[0],a[1],b[1],1e3*np.sqrt(np.mean([((pose(p,CN,D)-X[i])**2).sum(1) for i,D in enumerate(frames)]))))
    if not quiet:print('strings in her stance: %d of %d spots under the skin, deepest %.1f mm; off the straight line by %.1f mm'%((worst[:4]>0).any(0).sum(),n,1e3*max(0,worst[:4].max()-.001),1e3*np.sqrt(np.mean([((pose(p,CN,frames[k])-X[k])**2).sum(1)[~tie] for k in range(4)]))))
    U[st]+=(p-C)[node[st]];UW[st]=CN[node[st]];a=0
    for q in suit:k=iv[a:a+len(q['P'])];q['P']=U[k].copy();q['WT']=UW[k].copy();a+=len(k)

def line(P,own,hold,fst,lst,EW,need,SN_,V,N,F,SW,frames,sk,pose,turns=500):
    """evenly spaced lines over the skin, pulled straight in her stance; what they are carried by: the skin where they touch, their nearest touching points between"""
    unit=lambda q:q/(np.linalg.norm(q,axis=-1,keepdims=True)+1e-12);unw=lambda q:q/(q.sum(-1,keepdims=True)+1e-12);cap=lambda w:unw(np.maximum(w-np.sort(w,-1)[...,[-4]],0));m=len(P)
    def under(X,V,N,cand=30):
        t,b,q=nearest(X,V,F,cand);nn=unit((b[...,None]*N[F[t]]).sum(1));return t,b,q,nn,((X-q)*nn).sum(1)
    fr=[0,2]+list(range(4,len(frames),2));wf=np.array([.3,.3]+[.4/(len(fr)-2)]*(len(fr)-2));
    def carry(P,h,t,b):   # joint weights of every point
        W=(b[...,None]*SW[F[t]]).sum(1);W[hold]=EW[hold];on=(h<need+.0008)|hold
        for z in range(own[-1]+1):
            k=np.nonzero(own==z)[0];o=k[on[k]];g=k[~on[k]]
            if len(g):
                j=np.searchsorted(o,g);lo,hi=o[j-1],o[j];f=((g-lo)/(hi-lo))[:,None];W[g]=(1-f)*W[lo]+f*W[hi]
        for _ in range(1 if os.environ.get('HUG','1')=='1' else 10):Z=W.copy();Z[1:-1]=.5*W[1:-1]+.25*(W[:-2]+W[2:]);W=np.where(hold[:,None],W,Z)
        return W
    HUG=os.environ.get('HUG','1')=='1'
    if HUG:need=np.minimum(.6*np.maximum(need-.0012,0),.0016)+.0007
    valley=lambda P:(np.abs(P[:,0])<.045)&(P[:,2]>.03)&(P[:,1]<1.40)   # the string between the cups goes straight across
    for it in range(turns):
        t,b,q,nn,h=under(P,V,N);out=(h<need)&(h>-.05)&~hold
        if HUG:out|=(h>need)&(h<.09)&~hold&~valley(P)
        P=P+nn*np.where(out,need-h,0)[:,None];W=carry(P,np.where(out,need,h) if HUG else np.maximum(h,need*out),t,b);d=np.zeros((m,3))
        for w,k in zip(wf,fr):
            D=frames[k];R=np.einsum('vj,jab->vab',W,D[0]);Y=np.einsum('va,vab->vb',P,R)+W@D[1];g=np.zeros((m,3));g[1:-1]=.5*(Y[:-2]+Y[2:])-Y[1:-1]
            if k<4 and it%2==0:
                _,_,_,n2,h2=under(Y,*sk[k]);g+=n2*np.where((h2<need)&(h2>-.03),(need-h2)*1.5,0)[:,None]
            d+=w*np.einsum('vb,vab->va',g,R)
        P=np.where(hold[:,None],P,P+.9*d)
    if HUG:
        for _ in range(3):t,b,q,nn,h=under(P,V,N);P=P+nn*np.where(~hold&~(valley(P)&(h>need)),need-h,0)[:,None]
    t,b,q,nn,h=under(P,V,N);W=carry(P,h,t,b);W3=cap(W)
    if HUG:
        # three joints a point: the place at rest is the one that lies on the skin in her poses
        n1=nn.copy();n1[fst]=np.array([q_[0] for q_ in SN_]);n1[lst]=np.array([q_[-1] for q_ in SN_]);H=np.repeat(np.eye(3)[None]*.05,m,0);rhs=.05*P;T_=F[t]
        for k,D in enumerate(frames):
            w=3. if k<4 else 1.;SV,SN=sk[k];a=unit((b[...,None]*SN[T_]).sum(1));y=(b[...,None]*SV[T_]).sum(1)+a*need[:,None];R=np.einsum('vj,jab->vab',W3,D[0]);free=hold|(valley(P)&(h>need+.0008));y=np.where(free[:,None],pose(P,W3,D),y);H=H+w*np.einsum('nab,ncb->nac',R,R);rhs=rhs+w*np.einsum('nab,nb->na',R,y-W3@D[1])
        p=np.linalg.solve(H,rhs[...,None])[...,0];p[hold]=P[hold]
        for _ in range(6):Z=n1.copy();Z[1:-1]+=.5*(n1[:-2]+n1[2:]);n1=unit(np.where(hold[:,None],n1,Z))
        return p,W3,n1,P,h
    Y=[pose(P,W,frames[k]) for k in fr];H=np.repeat(np.eye(3)[None]*.02,m,0);rhs=.02*P
    for w,k,y in zip(wf,fr,Y):R=np.einsum('vj,jab->vab',W3,frames[k][0]);H=H+w*np.einsum('nab,ncb->nac',R,R);rhs=rhs+w*np.einsum('nab,nb->na',R,y-W3@frames[k][1])
    p=np.linalg.solve(H,rhs[...,None])[...,0];p[hold]=P[hold]
    raised=np.zeros(m);near_=~(fst|np.roll(fst,-1)|lst|np.roll(lst,1))
    for _ in range(10):   # clear of the skin by its own thickness in all of her stance, and out of it in the moves; shared along the string
        lack=np.zeros(m)
        for k,D in enumerate(frames):
            _,_,_,_,h2=under(pose(p,W3,D),*sk[k]);g=need if k<4 else np.minimum(need,.0008);lack=np.maximum(lack,np.where((h2<g)&(h2>-.03)&~hold,g-h2,0))
        lack=np.minimum(lack,.005-raised)
        for _ in range(4):q=lack.copy();q[1:]=np.maximum(q[1:],np.where(own[1:]==own[:-1],lack[:-1]*.8,0));q[:-1]=np.maximum(q[:-1],np.where(own[1:]==own[:-1],lack[1:]*.8,0));lack=np.where(hold,0,q)
        lack=np.maximum(np.minimum(lack,.005-raised),0)
        if lack.max()<2e-4:break
        raised+=lack*.8;p=p+nn*(lack*.8)[:,None]
    for it in range(40):   # corners rounded in her stance (a strap bridges them), never into the skin
        R=np.einsum('vj,jab->vab',W3,frames[it%2*2][0]);Y=np.einsum('va,vab->vb',p,R)+W3@frames[it%2*2][1];g=np.zeros((m,3));g[1:-1]=.5*(Y[:-2]+Y[2:])-Y[1:-1]
        _,_,_,n2,h2=under(Y,*sk[it%2*2]);g=g*.6;hh=h2+(g*n2).sum(1);g+=n2*np.where((hh<need)&(hh>-.03),need-hh,0)[:,None]*(it%2*0+1.);p=np.where(hold[:,None],p,p+np.einsum('vb,vab->va',g,R))
    n1=nn.copy();n1[fst]=np.array([q[0] for q in SN_]);n1[lst]=np.array([q[-1] for q in SN_]);on=(h<need+.0008)|hold
    for z in range(own[-1]+1):
        k=np.nonzero(own==z)[0];o=k[on[k]];n1[k]=np.stack([np.interp(k,o,n1[o,c_]) for c_ in range(3)],1)
    n1=unit(n1)
    for _ in range(20):Z=n1.copy();Z[1:-1]+=.5*(n1[:-2]+n1[2:]);n1=unit(np.where(hold[:,None],n1,Z))
    return p,W3,n1,P,h

def ride(v,turns=500,step=.007,quiet=False):
    """strings that ride the skin. Knots, bows and the places where a string is sewn on stay as laid; every plain run between two of them
    becomes one evenly spaced line, pulled straight in her stance (and, less, in her moves) while it slides over the skin. Where it touches, it is
    carried by exactly the skin under it, so no pose can sink it; where it hangs clear, by what carries its nearest touching points. The run's own
    cross-section, as on the XBV body, is swept along that line. (The rule that worked for DOA3's neck straps: cloth there rides the skin.)"""
    U,UW,C,CW,node,st,L,tie,fixed,FW,V,N,F,SW,frames,n,iv,suit=(v[k] for k in 'U UW C CW node st L tie fixed FW V N F SW frames n iv suit'.split())
    pose=v['pose'];unit=lambda q:q/(np.linalg.norm(q,axis=-1,keepdims=True)+1e-12);src,V0,N0,T0=v['src'];SU=np.concatenate(src)[v['first']]
    c0=np.zeros((n,3));np.add.at(c0,node[st],SU[st]);c0/=np.bincount(node[st],minlength=n)[:,None];A=L[:n,:n]>0;ds=np.linalg.norm(c0[:,None]-c0[None],axis=2)
    while 1:   # a slice that also touches the next but one: not a branch
        A3=(A.astype(int)@A.astype(int)>0)&A;ij=np.argwhere(np.triu(A3))
        if not len(ij):break
        i,j=ij[np.argmax(ds[ij[:,0],ij[:,1]])];A[i,j]=A[j,i]=False
    cl=[[k for k in range(len(fixed)) if L[i,n+k]>0] for i in range(n)];dg=A.sum(1);nape=np.zeros(n,bool);sub=np.arange(n)
    stop=tie|(dg>2)|np.array([len(q)>0 for q in cl])
    b=np.nonzero((C[:,2]<0)&(C[:,1]>1.42)&(np.abs(C[:,0])<.012))[0]
    if len(b):nape[b]=1;stop|=nape
    ends=dg<=1;runs=[];used=np.zeros(n,bool)
    def follow(s,a):
        r=[s,a]
        while not stop[r[-1]] and not ends[r[-1]]:
            q=[x for x in np.nonzero(A[r[-1]])[0] if x!=r[-2]]
            if not q or q[0]==s:break
            r.append(q[0])
        return r
    for s in np.nonzero(stop)[0]:
        for a in np.nonzero(A[s])[0]:
            if stop[a] or used[a]:continue
            r=follow(s,a)
            if not stop[r[-1]]:continue   # a loose tail
            used[r[1:-1]]=1;l=sum(ds[x,y] for x,y in zip(r,r[1:]))
            if l>.035:runs.append((r,l))
    unw=lambda q:q/(q.sum(-1,keepdims=True)+1e-12);cap=lambda w:unw(np.maximum(w-np.sort(w,-1)[...,[-4]],0))
    def under(X,V,N,cand=30,F=F):
        t,b,q=nearest(X,V,F,cand);nn=unit((b[...,None]*N[F[t]]).sum(1));return t,b,q,nn,((X-q)*nn).sum(1)
    if not runs:return
    # a knot, a bow: each slice moves as one, and slices near one another alike (else its halves follow the two collarbones and it is torn)
    inner=np.zeros(n,bool)
    for q,_ in runs:inner[q[1:-1]]=1
    KW=CW.copy()
    for _ in range(12):
        Z=(A.astype(float)@KW+KW)/(A.sum(1)+1)[:,None];KW=np.where((tie|inner)[:,None],KW,Z)
    UW=UW.copy()
    for x in st:
        if not inner[node[x]]:UW[x]=cap(KW[node[x]])
    # the lines: all runs in one array
    Q=[];S0=[];own=[];cut=[];nv=v['nb'];EN=[];SG=[]
    def root(i,j):   # where a run is joined to the knot or slice it ends at: only the points it shares triangles with
        a=[y for x in np.nonzero(node==j)[0] for y in nv[x] if node[y]==i];return np.unique(a) if a else np.nonzero(node==i)[0]
    for r,l in runs:
        e0,e1=root(r[0],r[1]),root(r[-1],r[-2]);EN.append((UW[e0].mean(0),UW[e1].mean(0)));a=c0[r].copy();a[0],a[-1]=SU[e0].mean(0),SU[e1].mean(0)
        kk=[0]   # two pieces of string that overlap a little are one line
        for i in range(1,len(r)-1):
            if np.linalg.norm(a[i]-a[kk[-1]])>.004 and np.linalg.norm(a[i]-a[-1])>.003 and (len(kk)<2 or (a[i]-a[kk[-1]])@(a[kk[-1]]-a[kk[-2]])>0):kk.append(i)
        kk.append(len(r)-1);a=a[kk];SG.append(kk)
        for _ in range(6):a[1:-1]=.5*a[1:-1]+.25*(a[:-2]+a[2:])
        s=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(a,axis=0),axis=1))]);M=max(6,int(round(s[-1]/step)))+1;u=np.linspace(0,1,M);c=C[r].copy();c[0],c[-1]=U[e0].mean(0),U[e1].mean(0);c=c[kk];sc=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(c,axis=0),axis=1))]);cut.append(len(own))
        S0.append((s/s[-1],a));Q.append(np.stack([np.interp(u,sc/sc[-1],c[:,k]) for k in range(3)],1));own+=[len(Q)-1]*M
    P=np.concatenate(Q);P0=P.copy();own=np.array(own);m=len(P);fst=np.r_[True,own[1:]!=own[:-1]];lst=np.r_[own[1:]!=own[:-1],True];hold=fst|lst;ix_=np.arange(m)
    EW=np.zeros((m,UW.shape[1]));need=np.zeros(m);SN_=[]
    for z,(r,l) in enumerate(runs):
        k=np.nonzero(own==z)[0];EW[k[0]],EW[k[-1]]=cap(EN[z][0]),cap(EN[z][1]);s,a=S0[z];_,_,_,sn,sh=under(a,V0,N0,40,T0);tc=sh<.0035;tc[[0,-1]]|=tc.sum()==0;x_=np.nonzero(tc)[0];sn=unit(np.stack([np.interp(s,s[x_],sn[x_,c_]) for c_ in range(3)],1));SN_.append(sn);rd=[]
        for i,x in enumerate(r[1:-1],1):q=SU[(node==x)];e=np.linalg.norm(a-q.mean(0),axis=1).argmin();rd.append(-min(0,((q-a[e])@sn[e]).min()))
        need[k]=min(.0045,np.percentile(rd,80))+v['least']
    sk=v['sk'];p,W3,n1,P,h=line(P,own,hold,fst,lst,EW,need,SN_,V,N,F,SW,frames,sk,pose,turns)
    def tang(a):
        g=np.gradient(a,axis=0) if len(a)>2 else np.repeat(a[1:]-a[:1],2,0);return unit(g)
    def frame(T,Nn):B=unit(np.cross(Nn-T*(Nn*T).sum(-1,keepdims=True),T));return np.stack([T,B,np.cross(T,B)],-2)
    X=U.copy();XW=UW.copy();moved=0
    for z,(r,l) in enumerate(runs):
        k=np.nonzero(own==z)[0];pl,wl,nl=p[k],W3[k],n1[k];s0,a=S0[z];sn=SN_[z];ta,tb=tang(a),tang(pl);s1=np.linspace(0,1,len(k));I=lambda s,xs,y:np.array([np.interp(s,xs,y[:,c]) for c in range(y.shape[1])])
        for i,x in enumerate(r[1:-1],1):
            e=int(np.searchsorted(SG[z],i));seg=range(max(0,e-2),min(len(a)-1,e+2))
            meet=lambda o:0<=o<len(r) and not any(node[q]==r[o] for y in np.nonzero(node==x)[0] for q in nv[y])
            ex=(.004 if meet(i+1) else 0)-(.004 if meet(i-1) else 0)   # two pieces of string that only meet: a little overlap
            for y in np.nonzero(node==x)[0]:
                best=None
                for e in seg:
                    g=a[e+1]-a[e];f=np.clip(((SU[y]-a[e])@g)/max(g@g,1e-12),0,1);dd=np.linalg.norm(SU[y]-a[e]-f*g)
                    if best is None or dd<best[0]:best=(dd,s0[e]+f*(s0[e+1]-s0[e]),a[e]+f*g)
                _,s,c=best;su=s;s=min(1,max(0,s+ex/l));Fa=frame(unit(I(su,s0,ta)),unit(I(su,s0,sn)));Fb=frame(unit(I(s,s1,tb)),unit(I(s,s1,nl)));o=Fa@(SU[y]-c);X[y]=I(s,s1,pl)+o@Fb;w=I(s,s1,wl);XW[y]=cap(w);moved+=1
    def rough(P,W):
        o=[]
        for D in frames[:4]:
            Y=pose(P,W,D);u=unit(np.diff(Y,axis=0));c=(u[:-1]*u[1:]).sum(1);o.append(np.degrees(np.arccos(np.clip(c,-1,1)))[~hold[1:-1]])
        return np.concatenate(o)
    if not quiet:
        c=rough(p,W3);lo=[];off=[]
        for k,D in enumerate(frames):_,_,_,_,h=under(pose(p,W3,D),*sk[k]);lo.append(((h<0)&(h>-.03)&~hold).mean()*100)
        print('strings riding the skin: %d runs (%s cm), %d points; bends in her stance: 95%% %.0f, most %.0f degrees; slid %.0f mm at most; line under the skin: stance %.1f%%, moves %.1f%%'%(len(runs),' '.join('%.0f'%(100*l) for _,l in runs),m,np.percentile(c,95),c.max(),1e3*np.linalg.norm(P-P0,axis=1).max(),np.mean(lo[:4]),np.mean(lo[4:])))
    a=0
    for q in suit:k=iv[a:a+len(q['P'])];q['P']=X[k].copy();q['WT']=XW[k].copy();a+=len(k)

def narrow(P,most=.030,r=.022):
    """cloth no wider than a strap: how far it reaches across, within a small ball"""
    u,iv=np.unique(np.round(P,5),axis=0,return_inverse=True);w=np.zeros(len(u))
    for i,p in enumerate(u):
        q=u[np.linalg.norm(u-p,axis=1)<r];q=np.concatenate([q-q.mean(0),np.zeros((3,3))]);V=np.linalg.svd(q,full_matrices=False)[2];w[i]=np.ptp(q@V[1])
    return (w<most)[iv.ravel()]
def ribbon(suit,skin,frames,src,quiet=False,step=.009):
    """a wide halter strap (a band with its trims) as one string: one line up over the shoulder to the nape on each side, and the whole band,
    trims and all, swept along it; its foot runs over into the cup"""
    src,V0,N0,T0=src;P,_=join(suit,'P');WT=np.concatenate([m['WT'] for m in suit]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first];UW=WT[first];SU=np.concatenate(src)[first]
    unit=lambda q:q/(np.linalg.norm(q,axis=-1,keepdims=True)+1e-12);cap=lambda w:(lambda q:q/(q.sum(-1,keepdims=True)+1e-12))(np.maximum(w-np.sort(w,-1)[...,[-4]],0))
    z=np.nonzero(U[:,1]>1.40)[0]
    if len(z)<30:return
    slim=narrow(U)[z]
    D=np.linalg.norm(U[z][:,None]-U[z][None],axis=2);G=D<.0205;nape=(np.abs(U[z,0])<.02)&(U[z,2]<0)&(U[z,1]>1.5)
    if not nape.any():return
    x=nape.copy()
    while 1:
        q=G[:,x].any(1)
        if (q==x).all():break
        x=q
    z=z[x];D=D[x][:,x];nape=nape[x];slim=slim[x]
    if np.ptp(U[z,2])<.09 or narrow(U[z],.0075)[nape].all():return   # no front to it, or only a string
    C=np.where(D<.022,D,9.);d=np.where(nape,np.abs(U[z,0]),9.)   # way from the nape
    for _ in range(80):
        q=np.minimum(d,(C+d[None]).min(1))
        if np.allclose(q,d):break
        d=q
    foot=[]
    for sd in(1,-1):
        q=(U[z,0]*sd>0)&(d<8)&~slim;foot.append(d[q].min() if q.any() else d[(U[z,0]*sd>0)&(d<8)].max())
    foot=[min(foot)]*2
    if min(foot)<.12:return   # not a strap all the way to the front
    runs=[];Q=[];own=[];S0=[];SN_=[];EW=[];need=[];who=[]
    V,N,F=join(skin,'P','N');SW=np.concatenate([q['WT'] for q in skin]);c=V[F].mean(1);d2=np.min([((c-q)**2).sum(1) for q in U[z][::3]],0);F=F[d2<.05**2];k,F=np.unique(F,return_inverse=True);F=F.reshape(-1,3);V,N,SW=V[k],N[k],SW[k]
    def posew(X,W,D):R=np.einsum('vj,jab->vab',W,D[0]);return np.einsum('va,vab->vb',X,R)+W@D[1]
    sk=[(posew(V,SW,D),unit(np.einsum('va,vab->vb',N,np.einsum('vj,jab->vab',SW,D[0])))) for D in frames]
    for sd,top in zip((1,-1),foot):
        g=np.nonzero((U[z,0]*sd>-.003)&(d<=top))[0];edge=np.arange(0,top+.008,.008);mid=lambda A,h:(A[h].min(0)+A[h].max(0))/2;a=[];c=[];s_=[]
        for e in edge:
            h=z[g[np.abs(d[g]-e)<.007]]
            if len(h)<3:continue
            # the middle of the band there: across it, half way between its edges
            for A,o in((SU,a),(U,c)):
                q=A[h]-A[h].mean(0);ax=np.linalg.svd(np.concatenate([q,np.zeros((3,3))]),full_matrices=False)[2][0];t_=q@ax;o.append(A[h].mean(0)+ax*(t_.min()+t_.max())/2)
            s_.append(e)
        a,c=np.array(a),np.array(c);a[0,0]=c[0,0]=0
        for A in(a,c):
            for _ in range(4):A[1:-1]=.5*A[1:-1]+.25*(A[:-2]+A[2:])
        s=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(a,axis=0),axis=1))]);sc=np.concatenate([[0],np.cumsum(np.linalg.norm(np.diff(c,axis=0),axis=1))]);M=int(round(s[-1]/step))+1;u=np.linspace(0,1,M)
        _,_,_,sn,_=(lambda t,b,q:(t,b,q,unit((b[...,None]*N0[T0[t]]).sum(1)),0))(*nearest(a,V0,T0,40));e0,e1=z[g[d[g]<.007]],z[g[d[g]>top-.007]];zz=len(Q)
        Q.append(np.stack([np.interp(u,sc/sc[-1],c[:,k]) for k in range(3)],1));own+=[zz]*M;w=np.zeros((M,UW.shape[1]));w[0]=cap(UW[z[nape]].mean(0));w[-1]=cap(UW[e1].mean(0));EW.append(w);S0.append((s/s[-1],a));SN_.append(sn);need+=[.0028]*M;runs.append(s[-1]);who.append((z[g],d[g],top))
    P=np.concatenate(Q);P0=P.copy();own=np.array(own);fst=np.r_[True,own[1:]!=own[:-1]];lst=np.r_[own[1:]!=own[:-1],True];hold=fst|lst
    p,W3,n1,P,h=line(P,own,hold,fst,lst,np.concatenate(EW),np.array(need),SN_,V,N,F,SW,frames,sk,posew)
    tang=lambda a:unit(np.gradient(a,axis=0))
    def frame(T,Nn):B=unit(np.cross(Nn-T*(Nn*T).sum(-1,keepdims=True),T));return np.stack([T,B,np.cross(T,B)],-2)
    X=U.copy();XW=UW.copy()
    ev=np.exp(-(D/.008)**2);ev/=ev.sum(1,keepdims=True);d_=ev@np.minimum(d,9.);dd_=dict(zip(z.tolist(),d_))   # neighbours across a join let go together
    for zz,(vs,dv,top) in enumerate(who):
        k=np.nonzero(own==zz)[0];pl,wl,nl=p[k],W3[k],n1[k];s0,a=S0[zz];sn=SN_[zz];ta,tb=tang(a),tang(pl);s1=np.linspace(0,1,len(k));I=lambda s,xs,y:np.array([np.interp(s,xs,y[:,c]) for c in range(y.shape[1])])
        for y,dy in zip(vs,dv):
            best=None
            for e in range(len(a)-1):
                g=a[e+1]-a[e];f=np.clip(((SU[y]-a[e])@g)/max(g@g,1e-12),0,1);dd=np.linalg.norm(SU[y]-a[e]-f*g)
                if best is None or dd<best[0]:best=(dd,s0[e]+f*(s0[e+1]-s0[e]),a[e]+f*g)
            _,s,c=best;Fa=frame(unit(I(s,s0,ta)),unit(I(s,s0,sn)));Fb=frame(unit(I(s,s1,tb)),unit(I(s,s1,nl)));q=I(s,s1,pl)+(Fa@(SU[y]-c))@Fb;w=I(s,s1,wl)
            f=np.clip((top-dd_[y])/.03,0,1);f=f*f*(3-2*f);X[y]=f*q+(1-f)*U[y];XW[y]=cap(f*w+(1-f)*UW[y])
    # the whole slice is raised by what its worst point needs: clear in her stance, not under the skin in the moves
    allv=np.concatenate([q[0] for q in who]);alld=np.concatenate([q[1] for q in who]);tp=np.concatenate([np.full(len(q[0]),q[2]) for q in who]);_,_,_,up,_=(lambda t,b,q:(t,b,q,unit((b[...,None]*N[F[t]]).sum(1)),0))(*nearest(X[allv],V,F,30))
    same=np.exp(-(np.linalg.norm(X[allv][:,None]-X[allv][None],axis=2)/.012)**2);same/=same.sum(1,keepdims=True);up=unit(same@up);close=np.linalg.norm(X[allv][:,None]-X[allv][None],axis=2)<.016;ease=np.clip((tp-alld)/.02,0,1);tot=np.zeros(len(allv))
    for _ in range(5):
        lack=np.zeros(len(allv))
        for k,D in enumerate(frames):
            t,b,q=nearest(posew(X[allv],XW[allv],D),sk[k][0],F,30);nn=unit((b[...,None]*sk[k][1][F[t]]).sum(1));h=((posew(X[allv],XW[allv],D)-q)*nn).sum(1);w_=.0012 if k<4 else .0003;lack=np.maximum(lack,np.where((h<w_)&(h>-.02),w_-h,0))
        if lack.max()<2e-4:break
        lack=same@np.where(close,lack[None],0).max(1);lack=np.minimum(lack,.004-tot)*ease;tot+=lack;_,ui=np.unique(allv,return_index=True);X[allv[ui]]+=(up*lack[:,None])[ui]
    trims(X,XW,SU,iv,suit,frames)
    if not quiet:print('ribbon round the neck as one string: %d points, %s cm a side; slid %.0f mm at most'%(len(z),' '.join('%.0f'%(100*l) for l in runs),1e3*np.linalg.norm(P-P0,axis=1).max()))
    a=0
    for q in suit:k=iv[a:a+len(q['P'])];q['P']=X[k].copy();q['WT']=XW[k].copy();a+=len(k)
    return X[np.unique(allv)]

def slide(so,V0,N0,T0,at,by,sigma=.045):
    """cloth moved along the suit's own body before it is fitted: round each place of `at` by `by` (metres; sideways: + is away from the middle), fading over sigma; it keeps its height off the skin"""
    for q in so:
        P=q['S0'];ok=np.abs(P).max(1)<5;X=P[ok];w=np.zeros(len(X))
        for c in at:w=np.maximum(w,np.exp(-((X-np.array(c))**2).sum(1)/(2*sigma**2)))
        def on(Y):
            t,b,p=nearest(Y,V0,T0,40);n=(b[...,None]*N0[T0[t]]).sum(1);n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-12;return p,n
        k=w>.02
        if not k.any():continue
        p,n=on(X[k]);h=((X[k]-p)*n).sum(1);p,n=on(X[k]+w[k][:,None]*np.array(by)*np.where(X[k][:,[0]]<0,[[-1,1,1]],[[1,1,1]]));X[k]=p+n*h[:,None];P=P.copy();P[ok]=X;q['S0']=P
def trims(X,XW,SU,iv,suit,frames,lo=1.30,reach=.006):
    """a trim is carried by the cloth it is sewn to: the same spot of the same triangle, the same way off it, the same joints"""
    G=iv[np.concatenate([m['T']+a for m,a in zip(suit,np.cumsum([0]+[len(m['P']) for m in suit]))])]
    unit=lambda q:q/(np.linalg.norm(q,axis=-1,keepdims=True)+1e-12);e=SU[G][:,[1,2,0]]-SU[G];l=np.linalg.norm(e,axis=2);ar=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1);w=ar/(l.max(1)+1e-9)
    wide=np.zeros(len(SU),bool);wide[G[w>.0068].ravel()]=1;cloth=G[wide[G].all(1)&(ar>1e-9)&(X[G][:,:,1].max(1)>lo-.03)]
    if len(cloth)<8:return
    t=np.unique(G);t=t[~wide[t]&(X[t,1]>lo)]
    if not len(t):return
    f,b,q=nearest(SU[t],SU,cloth,min(30,len(cloth)-1));k=np.linalg.norm(SU[t]-q,axis=1)<reach;t,f,b,q=t[k],f[k],b[k],q[k]
    def normals(P):
        n=np.zeros_like(P);c=np.cross(P[cloth[:,1]]-P[cloth[:,0]],P[cloth[:,2]]-P[cloth[:,0]])
        for i in range(3):np.add.at(n,cloth[:,i],c)
        # split copies of one spot share their normal
        return unit(n)
    def frame(P):
        T=cloth[f];n=unit((b[...,None]*normals(P)[T]).sum(1));a=P[T[:,1]]-P[T[:,0]];a=unit(a-n*(a*n).sum(1,keepdims=True));return np.stack([a,np.cross(n,a),n],1)
    A,B=frame(SU),frame(X);o=np.einsum('vij,vj->vi',A,SU[t]-q);T=cloth[f]
    of=np.einsum('vi,vij->vj',o,B);p0=(b[...,None]*X[T]).sum(1)+of;Wf=(b[...,None]*XW[T]).sum(1);W=np.maximum(Wf-np.sort(Wf,1)[:,[-4]],0);W=W/W.sum(1,keepdims=True)
    # only three joints fit a point: the place at rest is chosen so that in her poses it is where the cloth has it
    H=np.eye(3)[None]*.05+0*of[:,:,None];g=p0*.05
    for k,D in enumerate(frames):
        u=1. if k<4 else .25;M=lambda w:(np.einsum('vj,jab->vab',w,D[0]),w@D[1]);Q=0
        for i in range(3):R,tt=M(XW[T[:,i]]);Q=Q+b[:,[i]]*(np.einsum('va,vab->vb',X[T[:,i]],R)+tt)
        R,_=M(Wf);Q=Q+np.einsum('va,vab->vb',of,R);R,tt=M(W);H=H+u*np.einsum('vab,vcb->vac',R,R);g=g+u*np.einsum('vab,vb->va',R,Q-tt)
    X[t]=np.linalg.solve(H,g[...,None])[...,0];XW[t]=W
    print('trims carried by their cloth: %d points; three-joint limit moved them %.1f mm at most'%(len(t),1e3*np.linalg.norm(X[t]-p0,axis=1).max()))
def whole(m,k=14):
    """which triangles of a see-through piece have no hole in them: only those hide what is under them"""
    a=np.array([(i,j,k-i-j) for i in range(k+1) for j in range(k+1-i)])/float(k);uv=np.einsum('kc,tcx->tkx',a,m['UV'][m['T']]);h,w=m['tex'].shape[:2]
    q=(m['tex'][np.floor(uv[...,1]*h).astype(int)%h,np.floor(uv[...,0]*w).astype(int)%w,3]>=250).mean(1)
    return q==1
def over(src,suit,clear=.0012,reach=.016,most=.006,rounds=12):
    """a see-through top over a bikini keeps the bikini under it, and fitted to another body the inner cloth came through in specks: wherever the inner
    cloth lies under the top on the suit's own body, the top is raised just clear of it (points that share a place move together)"""
    n=0;big=0.
    for a,m in enumerate(suit):
        if not m.get('blend') or len(m['T'])<60:continue
        Pa,Ta=src[a],np.asarray(m['T']);_,iv=np.unique(np.round(m['P'],5),axis=0,return_inverse=True);iv=iv.ravel();N0=m['SN'] if 'SN' in m else m['N']
        for b,q in enumerate(suit):
            if b==a or not len(q['T']):continue
            Tb=np.asarray(q['T']);B=np.array([(1,0,0),(0,1,0),(0,0,1),(.5,.5,0),(0,.5,.5),(.5,0,.5),(1/3.,1/3.,1/3.),(.6,.2,.2),(.2,.6,.2),(.2,.2,.6)])
            X=np.einsum('kc,tcx->tkx',B,src[b][Tb]).reshape(-1,3);k=((X>Pa[Ta].min((0,1))-.01)&(X<Pa[Ta].max((0,1))+.01)).all(1)
            if not k.any():continue
            t,w,p=nearest(X[k],Pa,Ta,min(30,len(Ta)-1));nn=(w[...,None]*N0[Ta[t]]).sum(1);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12;d=X[k]-p;h=(d*nn).sum(1);side=np.linalg.norm(d-h[:,None]*nn,axis=1)
            ok=(h>-reach)&(h<-.0003)&(side<.003)
            if not ok.any():continue
            # (not a strap's own far side: only what lies well inside the top's edge, and isn't sewn into the same piece)
            _,ga=np.unique(np.round(np.concatenate([Pa,src[b]]),5),axis=0,return_inverse=True);ga=ga.ravel();TA=ga[Ta];TB=ga[Tb+len(Pa)];lab=np.arange(ga.max()+1)
            while 1:
                z=lab.copy()
                for G_ in(TA,TB):
                    lo=lab[G_].min(1)
                    for c in range(3):np.minimum.at(z,G_[:,c],lo)
                z=z[z]
                if (z==lab).all():break
                lab=z
            E={}
            for tr in TA:
                for x,y in((0,1),(1,2),(2,0)):e=tuple(sorted((tr[x],tr[y])));E[e]=E.get(e,0)+1
            U=np.zeros((len(lab),3));U[ga[:len(Pa)]]=Pa;rm=np.array([U[x]+(U[y]-U[x])*f for (x,y),c in E.items() if c==1 and x!=y for f in(0,.5)])
            apart=np.repeat(lab[TB[:,0]],len(B))[k]!=lab[TA[t,0]];ok&=apart
            if len(rm):ok&=np.sqrt(((X[k][:,None]-rm[None])**2).sum(2)).min(1)>.008
            if not ok.any():continue
            Y0=np.einsum('kc,tcx->tkx',B,q['P'][Tb]).reshape(-1,3)[k][ok];P0=m['P'].copy()
            for r in range(rounds):
                t,w,p=nearest(Y0,m['P'],Ta,min(30,len(Ta)-1));nn=(w[...,None]*m['N'][Ta[t]]).sum(1);nn/=np.linalg.norm(nn,axis=1,keepdims=True)+1e-12;h=((Y0-p)*nn).sum(1);s_=np.linalg.norm(Y0-p-h[:,None]*nn,axis=1)
                up=(h>-clear)&(h<.008)&(s_<.003)
                if not up.any():break
                g=np.zeros(iv.max()+1)
                for c in range(3):np.maximum.at(g,iv[Ta[t[up],c]],(h[up]+clear)*np.clip(w[up,c]*2,0,1))
                m['P']=m['P']+m['N']/(np.linalg.norm(m['N'],axis=1,keepdims=True)+1e-12)*np.minimum(g[iv],.002)[:,None]
            d=m['P']-P0;l=np.linalg.norm(d,axis=1,keepdims=True);m['P']=P0+d*np.minimum(1,most/np.maximum(l,1e-9));_u=np.unique(iv);n+=int((l>1e-6).sum());big=max(big,float(np.minimum(l,most).max()))
            s1=np.zeros((iv.max()+1,3));c1=np.bincount(iv);np.add.at(s1,iv,m['P']);m['P']=(s1/c1[:,None])[iv]
    if n:print('top raised clear of the cloth under it: %d points, up to %.1f mm'%(n,1e3*big))
def layers(src,suit,gap=(-.014,-.0004),margin=.005,waist=.22):
    """a top worn over a bikini: which triangles of the inner cloth lie, on the suit's own body, wholly under another piece of cloth (well inside its
    edge; tops only: under a skirt it all stays, for when it lifts). Fitted to another body the two are a hair apart, and the inner one would come through"""
    V=np.concatenate(src);off=np.cumsum([0]+[len(p) for p in src]);T=np.concatenate([m['T']+o for m,o in zip(suit,off)]);solid=np.concatenate([whole(m) if m.get('blend') else np.ones(len(m['T']),bool) for m in suit])
    _,iv=np.unique(np.round(V,5),axis=0,return_inverse=True);iv=iv.ravel();n=iv.max()+1;G=iv[T];U=np.zeros((n,3));U[iv]=V;par=np.arange(n)
    while 1:
        q=par.copy()
        for a,b in((0,1),(1,2),(2,0)):np.minimum.at(q,G[:,a],par[G[:,b]]);np.minimum.at(q,G[:,b],par[G[:,a]])
        q=q[q]
        if (q==par).all():break
        par=q
    lab=par[G[:,0]];f=np.cross(U[G[:,1]]-U[G[:,0]],U[G[:,2]]-U[G[:,0]]);ar=np.linalg.norm(f,axis=1)/2;N=np.concatenate([m['SN'] if 'SN' in m else m['N'] for m in suit]);f*=np.sign((f*N[T].sum(1)).sum(1))[:,None];VN=np.zeros((n,3))
    for k in range(3):np.add.at(VN,G[:,k],f)
    VN/=np.linalg.norm(VN,axis=1,keepdims=True)+1e-15;hide=np.zeros(len(T),bool)
    for c in np.unique(lab):
        o=(lab==c)&solid
        if ar[o].sum()<.012:continue
        B=G[o];E={}
        for t in B:
            for a,b in((0,1),(1,2),(2,0)):k=tuple(sorted((t[a],t[b])));E[k]=E.get(k,0)+1
        rim=np.array([U[a]+(U[b]-U[a])*x for (a,b),k in E.items() if k==1 and a!=b for x in(0,.5)]);vs=np.unique(G[lab!=c]);vs=vs[(U[vs]>U[B].min((0,1))-.01).all(1)&(U[vs]<U[B].max((0,1))+.01).all(1)]
        if not len(vs):continue
        t,b,p=nearest(U[vs],U,B,min(30,len(B)-1));nn=(b[...,None]*VN[B[t]]).sum(1);d=U[vs]-p;h=(d*nn).sum(1);side=np.linalg.norm(d-h[:,None]*nn,axis=1);r=np.sqrt(((U[vs][:,None]-rim[None])**2).sum(2).min(1)) if len(rim) else np.full(len(vs),9.)
        k=np.zeros(n,bool);k[vs[(h>gap[0])&(h<gap[1])&(side<.004)&(r>margin)]]=1;hide|=(lab!=c)&k[G].all(1)&(U[G][:,:,1]>waist).all(1)
    return [hide[a:b] for a,b in zip(np.cumsum([0]+[len(m['T']) for m in suit])[:-1],np.cumsum([len(m['T']) for m in suit]))]
def skirt(suit,skin,frames,posed,cap,hem=1.0,off=.006,want=.004,most=.024):
    """cloth hanging clear of the skin below the hips goes with the waist only, and the thighs come through it when the fighter stands wide:
    each spot follows the leg under it by as much as it needs, and what is still short is let out a little"""
    P,T=join(suit,'P');W=np.concatenate([m['WT'] for m in suit]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first].copy();UW=W[first].copy();G=iv[T];G=G[(G[:,0]!=G[:,1])&(G[:,1]!=G[:,2])&(G[:,0]!=G[:,2])]
    V,N,F=join(skin,'P','N');SW=np.concatenate([m['WT'] for m in skin]);f=F[(V[F].mean(1)[:,1]<hem+.15)&(V[F].mean(1)[:,1]>.45)&(np.abs(V[F].mean(1)[:,0])<.32)];kk,f=np.unique(f,return_inverse=True);f=f.reshape(-1,3);V,N,SW=V[kk],N[kk],SW[kk]
    un=lambda n:n/(np.linalg.norm(n,axis=1,keepdims=True)+1e-12);low=np.nonzero(U[:,1]<hem+.05)[0]
    if not len(low):return
    t,b,q=nearest(U[low],V,f);n=un((b[...,None]*N[f[t]]).sum(1));h=((U[low]-q)*n).sum(1);H=np.zeros(len(U));H[low]=h;tgt=UW.copy();tgt[low]=(b[...,None]*SW[f[t]]).sum(1);hang=(H>off)&(U[:,1]<hem);vn=np.zeros_like(U);vn[low]=n
    par=np.arange(len(U))   # only skirts: a piece as wide as the hips, a good part of it well clear of the skin; shorts, knots and laces stay as laid
    while 1:
        q_=par.copy()
        for i,j in((0,1),(1,2),(2,0)):np.minimum.at(q_,G[:,i],par[G[:,j]]);np.minimum.at(q_,G[:,j],par[G[:,i]])
        q_=q_[q_]
        if (q_==par).all():break
        par=q_
    ok=np.zeros(len(U),bool)
    for c in np.unique(par[low]):
        k=(par==c)&(U[:,1]<hem)
        if k.sum()<20:continue
        far=H[k]>.02;wide=np.ptp(U[k][far][:,0]) if far.sum()>3 else 0
        if far.mean()>.1:print('  low piece: %d points, %.0f%% well clear, %.0f cm wide%s'%(k.sum(),100*far.mean(),100*wide,', a skirt' if wide>.26 and far.mean()>.25 else ''))
        if wide>.26 and far.mean()>.25:ok|=par==c
    hang&=ok
    G=G[hang[G].any(1)&(U[G][:,:,1]<hem+.03).all(1)]
    if len(G)<20 or not len(frames):return
    E=np.unique(np.sort(np.concatenate([G[:,[0,1]],G[:,[1,2]],G[:,[2,0]]]),1),axis=0);deg=np.maximum(np.bincount(E.ravel(),minlength=len(U)),1)[:,None]
    def even(X,on,k):
        for _ in range(k):
            a=quick.around(E,X,len(X),np.ones(len(X),bool));X=np.where(on[:,None],.5*X+.5*a/deg,X)
        return X
    tgt=even(tgt,hang,5);vn=un(even(vn,hang,3));ba=np.array([(i,j,3-i-j) for i in range(4) for j in range(4-i)])/3.;tri=np.repeat(G,len(ba),0);wt=np.tile(ba,(len(G),1));B=[posed([dict(P=V,N=N,WT=SW)],d)[0] for d in frames]
    def short(X,XW):
        need=np.zeros(len(U));bad=[]
        for d,s in zip(frames,B):
            A=posed([dict(P=X,N=X*0,WT=XW)],d)[0]['P'];p=np.einsum('kc,tcx->tkx',ba,A[G]).reshape(-1,3);t,b,q=nearest(p,s['P'],f);n=un((b[...,None]*s['N'][f[t]]).sum(1));g=((p-q)*n).sum(1);g=np.where(g<-.13,1,g);bad.append((g<-.0005).mean())
            for c in range(3):np.maximum.at(need,tri[:,c],np.where(wt[:,c]>.3,want-g,0))
        return need,100*np.mean(bad[:4]),100*np.mean(bad[4:])
    a=np.zeros(len(U));lift=np.zeros(len(U));mix=lambda a:cap(UW*(1-a[:,None])+tgt*a[:,None]);log=[]
    for r in range(9):
        need,s,m=short(U+vn*lift[:,None],mix(a));log.append('%.1f/%.1f'%(s,m))
        if r==8:break
        if r<5:
            z=np.where(hang&(need>0),np.minimum(a+.25,1),a)
            for _ in range(3):
                y=z.copy();np.maximum.at(y,E[:,0],z[E[:,1]]-.12);np.maximum.at(y,E[:,1],z[E[:,0]]-.12);z=np.where(hang,y,0)
            a=z
        else:
            z=np.where(hang,np.minimum(lift+np.maximum(need,0),most),0)
            for _ in range(3):
                y=z.copy();np.maximum.at(y,E[:,0],z[E[:,1]]*.75);np.maximum.at(y,E[:,1],z[E[:,0]]*.75);z=np.where(hang,y,0)
            lift=z
    U=U+vn*lift[:,None];XW=np.where(hang[:,None],mix(a),UW);at=0
    for m in suit:k=iv[at:at+len(m['P'])];m['P']=U[k].copy();m['WT']=XW[k].copy();at+=len(k)
    print('hanging cloth: %d points; legs through it, stance/moves: %s %%; follows the leg by %.2f, let out %.1f mm at most'%(hang.sum(),' > '.join(log),a[hang].mean(),1e3*lift.max()))
def hug(suit,skin,frames,cap,low=1.12,top0=.0006,near=.009,slope=.30,rounds=3,cloth=.0,laid=None):
    """the last word on the upper body: every string, trim and band is pressed down until its underside lies on the skin, and is carried by
    exactly the skin under it; the cloth it is sewn to comes along, less and less with distance. Only the bit across the cleavage may span."""
    far=lambda x:np.sqrt(np.maximum(((x**2).sum(1)[:,None]+(x**2).sum(1)[None]-2*x@x.T),0)).astype('f4')
    un=lambda n:n/(np.linalg.norm(n,axis=-1,keepdims=True)+1e-12)
    P,T=join(suit,'P');W=np.concatenate([m['WT'] for m in suit]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first].copy();UW=W[first].copy();G=iv[T]
    e=U[G][:,[1,2,0]]-U[G];l=np.linalg.norm(e,axis=2);w=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1)/(l.max(1)+1e-9);wide=np.zeros(len(U),bool);wide[G[w>.0068].ravel()]=1
    V,N,F=join(skin,'P','N');SW=np.concatenate([m['WT'] for m in skin]);box=U[:,1]>low-.06;ix=np.nonzero(box)[0]
    if not len(ix):return
    f=F[(V[F].mean(1)[:,1]>low-.12)&(np.abs(V[F].mean(1)[:,0])<np.abs(U[ix,0]).max()+.05)];kk,f=np.unique(f,return_inverse=True);f=f.reshape(-1,3);V,N,SW=V[kk],N[kk],SW[kk]
    pose=lambda X,W,D:np.einsum('va,vab->vb',X,np.einsum('vj,jab->vab',W,D[0]))+W@D[1]
    sk=[(pose(V,SW,D),un(np.einsum('va,vab->vb',N,np.einsum('vj,jab->vab',SW,D[0])))) for D in frames]
    def under(X):t,b,q=nearest(X,V,f,30);n=un((b[...,None]*N[f[t]]).sum(1));return f[t],b,q,n,((X-q)*n).sum(1)
    loc=np.full(len(U),-1);loc[ix]=np.arange(len(ix));Gs=loc[G];Gs=Gs[(Gs>=0).all(1)&(~wide[G]).any(1)];Gs=Gs[(Gs[:,0]!=Gs[:,1])&(Gs[:,1]!=Gs[:,2])&(Gs[:,0]!=Gs[:,2])]
    Es=np.unique(np.sort(np.concatenate([Gs[:,[0,1]],Gs[:,[1,2]],Gs[:,[2,0]]]),1),axis=0)
    def lowest(hv,X):   # a point's own height, or the lowest along the sides that leave it: a string must not dip between its points
        o=hv.copy()
        for c in(1/3,.5,2/3):
            hm=under(X[Es[:,0]]*(1-c)+X[Es[:,1]]*c)[4]
            np.minimum.at(o,Es[:,0],hm);np.minimum.at(o,Es[:,1],hm)
        return o
    top=top0+.0010*np.clip((U[ix,1]-1.42)/.03,0,1)   # a hair more over the collarbones and the neck, where the skin bends most
    x=U[ix].copy();thin=~wide[ix];tot=np.zeros(len(ix));h0=None
    for r in range(rounds):
        t,b,q,n,h=under(x)
        if h0 is None:h0=h.copy()
        dm=far(x);floor=np.where(dm<near,(lowest(h,x) if r else h)[None],9.).min(1);K=np.exp(-(dm/.007)**2);K/=K.sum(1,keepdims=True);valley=(np.abs(x[:,0])<.045)&(x[:,2]>.03)&(x[:,1]<1.40);src=thin|(cloth>0)&(floor<cloth)
        s=np.where(src&~valley&(x[:,1]>low),np.clip(floor-top,-.004,.045),0);down=s<0;up_=np.where(down,-s,0);s=np.maximum(s,0)
        s=np.maximum(s,(s[None]-slope*dm).max(1));s=np.where(valley,np.minimum(s,.5*np.maximum(floor-top,0)),np.minimum(s,np.maximum(floor-top,0)));s*=np.clip((x[:,1]-low+.05)/.05,0,1)
        up_=np.maximum(up_,(np.where(dm<.02,up_[None]-.12*dm,0)).max(1));s=np.where(s>1e-5,s,-np.maximum(up_,0));s=np.where(thin|(s>0),K@s,s);n=un(K@n);x=x-n*s[:,None];tot+=np.abs(s)
    if laid is not None:   # pieces of string that only touch on the suit's own body: their ends are brought together again
        s0=laid[first][ix];lab=np.arange(len(ix));Ga=loc[G];Ga=Ga[(Ga>=0).all(1)]
        while 1:
            q_=lab.copy()
            for i,j in((0,1),(1,2),(2,0)):np.minimum.at(q_,Ga[:,i],lab[Ga[:,j]]);np.minimum.at(q_,Ga[:,j],lab[Ga[:,i]])
            q_=q_[q_]
            if (q_==lab).all():break
            lab=q_
        d0=far(s0);meet_=np.argwhere((d0<.006)&(lab[:,None]!=lab[None])&thin[:,None]&np.triu(np.ones((len(ix),)*2,bool)));gp=[];mv=np.zeros_like(x)
        groups=[]
        for i,j in meet_:   # one joint: the same two pieces, near one another
            for g in groups:
                if g[0]==(lab[i],lab[j]) and np.linalg.norm(s0[i]-s0[g[1][0][0]])<.02:g[1].append((i,j));break
            else:groups.append(((lab[i],lab[j]),[(i,j)]))
        for _ in range(4):
            gp.append(0.)
            for (a_,b_),pr in groups:
                pr=np.array(pr);i,j=pr[:,0],pr[:,1];e_=((x[j]-x[i])-(s0[j]-s0[i])).mean(0);l_=np.linalg.norm(e_);gp[-1]=max(gp[-1],l_)
                if l_<2e-4 or l_>.03:continue
                fa,fb=thin[i].mean(),thin[j].mean();wa=.5 if fb>.5 else 1.
                for c_,ii,sg,wt in((a_,i,1,wa),(b_,j,-1,1-wa)):
                    k_=np.nonzero(lab==c_)[0];r_=np.sqrt(((s0[k_][:,None]-s0[ii][None])**2).sum(2)).min(1);x[k_]+=sg*wt*e_*np.clip(1.15-r_/.035,0,1)[:,None]
        print('string joints: %d, open by %s mm'%(len(groups),' > '.join('%.1f'%(1e3*g) for g in gp)))
        # pulled straight: sideways kinks are smoothed out along the skin (knots, bows and the ends sewn to cloth stay)
        th=np.nonzero(thin)[0];cl=np.nonzero(~thin)[0];kink=[]
        if len(th)>20:
            for _ in range(14):
                X_=x[th];dm=far(X_);g=(dm<.026).astype(float);g/=g.sum(1,keepdims=True);c=g@X_;C_=np.einsum('ij,ja,jb->iab',g,X_,X_)-np.einsum('ia,ib->iab',c,c);ev,V_=np.linalg.eigh(C_);line_=(ev[:,1]<.22*ev[:,2]);t_=V_[:,:,2];n_=under(X_)[3];lat=un(np.cross(n_,t_))
                k8=np.exp(-(dm/.010)**2);k8/=k8.sum(1,keepdims=True);w_=np.exp(-(dm/.021)**2);w_/=w_.sum(1,keepdims=True);own_=k8@X_;off_=((w_@X_-own_)*lat).sum(1)
                free=line_*(np.clip((np.sqrt(((X_[:,None]-x[cl][None])**2).sum(2)).min(1)-.004)/.012,0,1) if len(cl) else 1.);mv_=k8@(off_*free);kink.append(1e3*np.percentile(np.abs(off_*free),95));x[th]+=lat*(mv_*.8)[:,None]
            print('kinks along the strings (95%%): %.1f > %.1f mm'%(kink[0],kink[-1]))
        t,b,q,n,h=under(x);dm=far(x);fl=np.where(dm<near,lowest(h,x)[None],9.).min(1);K=np.exp(-(dm/.007)**2);K/=K.sum(1,keepdims=True);valley=(np.abs(x[:,0])<.045)&(x[:,2]>.03)&(x[:,1]<1.40);x=x-un(K@n)*np.where(thin&~valley&(x[:,1]>low),K@np.clip(fl-top,-.004,.004),0)[:,None]
    t,b,q,n,h=under(x);share=np.clip(tot/.0025,0,1);share=np.where(thin&(h<.012),1.,share)*np.clip((x[:,1]-low+.05)/.05,0,1)
    dm=far(x)<.006;share=(dm@share)/dm.sum(1);Wt=(b[...,None]*SW[t]).sum(1);K=np.exp(-(far(x)/.006)**2);K/=K.sum(1,keepdims=True);Wt=np.where(thin[:,None],K@Wt,Wt);W3=cap(share[:,None]*Wt+(1-share)[:,None]*UW[ix])
    H=np.repeat(np.eye(3)[None]*.05,len(ix),0);rhs=.05*x
    for k,D in enumerate(frames):   # three joints a point: the place at rest that lies on the skin in her poses
        u=3. if k<4 else 1.;SV,SN=sk[k];y=(b[...,None]*SV[t]).sum(1)+un((b[...,None]*SN[t]).sum(1))*h[:,None];old=pose(x,W3,D);y=share[:,None]*y+(1-share)[:,None]*old;R=np.einsum('vj,jab->vab',W3,D[0]);H+=u*np.einsum('nab,ncb->nac',R,R);rhs+=u*np.einsum('nab,nb->na',R,y-W3@D[1])
    x=np.linalg.solve(H,rhs[...,None])[...,0];dm=far(x);K=np.exp(-(dm/.007)**2);K/=K.sum(1,keepdims=True);tot2=np.zeros(len(x));lg=[]
    for r in range(5):   # in her stance no side of a string goes under: the whole slice comes up by what its worst spot lacks
        lack=np.zeros(len(x));bad=0
        for k in(0,2) if r else range(4):
            D=frames[k];SV,SN=sk[k];X=pose(x,W3,D);u=lambda Q:(lambda t_,b_,q_:((Q-q_)*un((b_[...,None]*SN[f[t_]]).sum(1))).sum(1))(*nearest(Q,SV,f,30))
            hv=u(X)
            for c in(1/3,.5,2/3):
                hm=u(X[Es[:,0]]*(1-c)+X[Es[:,1]]*c);l_=np.where(hm>-.02,top[Es].max(1)-hm,0);np.maximum.at(lack,Es[:,0],l_);np.maximum.at(lack,Es[:,1],l_);bad=max(bad,(hm<0).mean())
            lack=np.maximum(lack,np.where(thin&(hv>-.02),top-hv,0))
        lg.append('%.1f'%(100*bad))
        if r==4:break
        lack=np.where(thin,np.maximum(lack,0),0);lack=np.where(dm<near,lack[None],0).max(1);lack=np.maximum(lack,(np.where(dm<.02,lack[None]-.12*dm,0)).max(1));lack=np.minimum(K@np.where(thin,lack,lack*.7),.005-tot2);lack=np.maximum(lack,0);tot2+=lack;x=x+n*lack[:,None]
    print('string sides under the skin in her stance: '+' > '.join(lg)+' %%, raised %.1f mm at most'%(1e3*tot2.max()));U[ix]=x;UW[ix]=W3;a=0
    for m in suit:k=iv[a:a+len(m['P'])];m['P']=U[k].copy();m['WT']=UW[k].copy();a+=len(k)
    print('pressed onto the skin: strings from %.1f mm off (90%%) to %.1f; cloth from %.1f to %.1f; moved %.0f mm at most'%(*(1e3*np.percentile(a_[k_],90) for k_ in(thin,~thin) for a_ in(h0,h)),1e3*tot.max()))
def refine(ms,where,cap,long=.012,passes=2,curve=.75,most=2600,fade=lambda p:1.):
    """finer skin where it bends most (collarbones, neck, shoulders): long edges are halved, the new point on the curve its two ends' normals make.
    Edges are chosen by place, so parts that meet split alike and no crack opens; the skin's own open rim stays as it is"""
    n0_=sum(len(m['P']) for m in ms)
    for ps in range(passes):
        P=np.concatenate([m['P'] for m in ms]);N=np.concatenate([m['N'] for m in ms]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first];UN=np.zeros_like(U);np.add.at(UN,iv,N);UN/=np.linalg.norm(UN,axis=1,keepdims=True)+1e-12
        a=0;off=[];cnt={}
        for m in ms:
            off.append(a)
            for t in iv[np.asarray(m['T'])+a]:
                for x,y in((t[0],t[1]),(t[1],t[2]),(t[2],t[0])):
                    if x!=y:k=(min(x,y),max(x,y));cnt[k]=cnt.get(k,0)+1
            a+=len(m['P'])
        E=np.array([k for k,c in cnt.items() if c>1]);l=np.linalg.norm(U[E[:,0]]-U[E[:,1]],axis=1);k=(l>long)&where((U[E[:,0]]+U[E[:,1]])/2);E=E[k][np.argsort(-l[k])][:most];mark=set(map(tuple,E.tolist()))
        if not mark:break
        def spot(x,y):
            a_,b_,na,nb=U[x],U[y],UN[x],UN[y];m_=(a_+b_)/2;return m_+curve*fade(m_)*.5*((-((m_-a_)@na))*na+(-((m_-b_)@nb))*nb)
        at={}
        for m,o in zip(ms,off):
            nn=len(m['P']);new={};pairs=[];T2=[];g=iv[o:o+nn]
            def mid(x,y):
                q=(min(x,y),max(x,y))
                if q not in new:new[q]=nn+len(pairs);pairs.append(q)
                return new[q]
            for t in np.asarray(m['T']).tolist():
                s=[(min(g[t[i]],g[t[(i+1)%3]]),max(g[t[i]],g[t[(i+1)%3]])) in mark for i in range(3)];c=sum(s)
                if c==0:T2.append(t);continue
                if c==3:x,y,z=t;p,q,r=mid(x,y),mid(y,z),mid(z,x);T2+=[[x,p,r],[p,y,q],[r,q,z],[p,q,r]];continue
                i=s.index(True) if c==1 else (s.index(False)+1)%3;x,y,z=t[i],t[(i+1)%3],t[(i+2)%3];p=mid(x,y)
                if c==1:T2+=[[x,p,z],[p,y,z]]
                else:
                    q=mid(y,z);d1=np.linalg.norm(m['P'][x]-(m['P'][y]+m['P'][z])/2);d2=np.linalg.norm((m['P'][x]+m['P'][y])/2-m['P'][z]);T2+=[[p,y,q]]+([[x,p,q],[x,q,z]] if d1<d2 else [[x,p,z],[p,q,z]])
            if not pairs:continue
            pr=np.array(pairs)
            for f,v in list(m.items()):
                if isinstance(v,np.ndarray) and v.ndim==2 and len(v)==nn and f!='T' and v.dtype.kind=='f':
                    q=(v[pr[:,0]]+v[pr[:,1]])/2
                    if f in('N','SN'):q/=np.linalg.norm(q,axis=1,keepdims=True)+1e-12
                    if f=='WT':q=cap(q)
                    if f=='P':q=np.array([at.setdefault((min(g[x],g[y]),max(g[x],g[y])),None) if at.get((min(g[x],g[y]),max(g[x],g[y]))) is not None else at.__setitem__((min(g[x],g[y]),max(g[x],g[y])),spot(min(g[x],g[y]),max(g[x],g[y]))) or at[(min(g[x],g[y]),max(g[x],g[y]))] for x,y in pairs])
                    m[f]=np.concatenate([v,q])
            m['T']=np.array(T2)
    print('skin made finer: %d points, from %d'%(sum(len(m['P']) for m in ms),n0_))
def calm(ms,where,sigma=.012,much=.8):
    """light falls smoothly over the collarbones: normals averaged over a little round each point (same side of the body only)"""
    P=np.concatenate([m['P'] for m in ms]);N=np.concatenate([m['N'] for m in ms]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first];UN=np.zeros_like(U);np.add.at(UN,iv,N);UN/=np.linalg.norm(UN,axis=1,keepdims=True)+1e-12
    T=np.concatenate([np.asarray(m['T'])+a for m,a in zip(ms,np.cumsum([0]+[len(m['P']) for m in ms]))]);G=iv[T];f=np.cross(U[G[:,1]]-U[G[:,0]],U[G[:,2]]-U[G[:,0]]);ar=np.zeros(len(U))
    for k in range(3):np.add.at(ar,G[:,k],np.linalg.norm(f,axis=1))
    w=where(U);i=np.nonzero(w>0)[0];O=UN.copy()
    for a in range(0,len(i),400):
        j=i[a:a+400];d=((U[j][:,None]-U[None])**2).sum(2);g=np.exp(-d/(2*sigma**2))*np.clip(UN[j]@UN.T-.2,0,None)*ar[None];n=g@UN;n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-12;q=(w[j]*much)[:,None];n=UN[j]*(1-q)+n*q;O[j]=n/np.linalg.norm(n,axis=1,keepdims=True)
    a=0
    for m in ms:g=iv[a:a+len(m['P'])];k=w[g]>0;m['N'][k]=O[g][k];a+=len(m['P'])
def draw_in(suit,skin,cap,rest=.0028,share=.15,rad=.011,wrad=.020,rounds=4,floor=.0012,frames=(),posed=None):
    """thin straps keep the path they have in their own game and are drawn in towards the skin: every spot of a strap moves with its
    surroundings (a blur over 1 cm), so nothing bends; their joint weights are evened out along the strap the same way"""
    P,T=join(suit,'P');W=np.concatenate([m['WT'] for m in suit]);_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first].copy();UW=W[first].copy();G=iv[T]
    e=U[G][:,[1,2,0]]-U[G];l=np.linalg.norm(e,axis=2);w=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1)/(l.max(1)+1e-9);wide=np.zeros(len(U),bool);wide[G[w>.0068].ravel()]=1;used=np.zeros(len(U),bool);used[G.ravel()]=1
    s=np.nonzero(~wide&used&(U[:,1]>1.05))[0];c=U[wide]
    if len(s)<20:print('no thin straps');return
    free=quick.dist(U[s],c,.0221) if len(c) else np.full(len(s),9.);a=np.clip((free-.004)/.018,0,1);a=a*a*(3-2*a);V,N,F=join(skin,'P','N');un=lambda n:n/(np.linalg.norm(n,axis=-1,keepdims=True)+1e-12)
    at_=np.full(len(U),-1);at_[s]=np.arange(len(s));e_=np.concatenate([at_[G[:,[0,1]]],at_[G[:,[1,2]]],at_[G[:,[2,0]]]]);e_=e_[(e_>=0).all(1)];lb=np.arange(len(s))
    while 1:   # a few thin points in a wider strap are not a strap of their own: moved without the points beside them they made it jagged
        z=lb.copy();np.minimum.at(z,e_[:,0],lb[e_[:,1]]);np.minimum.at(z,e_[:,1],lb[e_[:,0]]);z=z[z]
        if (z==lb).all():break
        lb=z
    few=0
    for l_ in np.unique(lb):
        z=lb==l_
        if np.linalg.norm(np.ptp(U[s[z]],axis=0))<.05:few+=int((a[z]>0).sum());a[z]=0
    if few:print('thin points left with the wider cloth round them: %d'%few)
    # finely cut rows within a wide band that spans clear of the body (suit 155's braces) stay with the band: drawn in alone they pinched it
    in_=np.zeros(len(U),bool);in_[s]=1;by=np.unique(G[in_[G].any(1)]);by=by[wide[by]]
    if len(by):
        t_,b_,q_=nearest(U[by],V,F,30);n_=un((b_[...,None]*N[F[t_]]).sum(1));hb=((U[by]-q_)*n_).sum(1);was=a.copy()
        for i in np.nonzero(a>0)[0]:
            z=np.linalg.norm(U[by]-U[s[i]],axis=1)<.045
            if z.sum()>2:x=np.clip((np.median(hb[z])-.016)/.010,0,1);a[i]*=1-x*x*(3-2*x)
        if (was-a>.5).any():print('thin points left in a band that hangs clear: %d'%(was-a>.5).sum())
    if not (a>0).any():return
    d2=((U[s][:,None]-U[s][None])**2).sum(2);k=np.exp(-d2/(2*rad**2));k/=k.sum(1,keepdims=True);kw=np.exp(-d2/(2*wrad**2));kw/=kw.sum(1,keepdims=True)
    def gap(X):t,b,q=nearest(X,V,F,30);n=un((b[...,None]*N[F[t]]).sum(1));return ((X-q)*n).sum(1),n
    h0,_=gap(U[s])
    for r in range(rounds):
        h,n=gap(U[s]);want=np.where(h>rest,rest+(h-rest)*(share if r==0 else .5),h);D=(want-h)[:,None]*n*a[:,None];U[s]+=k@D
    for r in range(4):   # and out again where that put it under, together with what is round it
        h,n=gap(U[s]);need=np.maximum(floor-h,0)*(h>-.02)*(a>.02)
        if need.max()<1e-4:break
        z=(np.exp(-d2/(2*.006**2))*need[None]).max(1);U[s]+=(k@(z[:,None]*n))*1.15
    X=kw@UW[s];UW[s]=cap(UW[s]*(1-a[:,None])+X*a[:,None]);SW=np.concatenate([m['WT'] for m in skin]);lift=np.zeros(len(s));_,n0=gap(U[s]);n0=un(k@n0)
    if len(frames):   # clear of the skin in her stance too, not only at rest: raised by what each spot needs, shared along the strap
        c_=V[F].mean(1);F2=F[quick.dist(c_,U[s],.0501)<.05];B=[posed([dict(P=V,N=N,WT=SW)],f)[0] for f in frames];wide_k=np.exp(-d2/(2*.012**2));log=[]
        for r in range(5):
            need=np.zeros(len(s));bad=0
            for f,b_ in zip(frames,B):
                A=posed([dict(P=U[s]+n0*lift[:,None],N=n0,WT=UW[s])],f)[0]['P'];t,b,q=nearest(A,b_['P'],F2,30);nn=un((b[...,None]*b_['N'][F2[t]]).sum(1));g=((A-q)*nn).sum(1);z=(g<floor)&(g>-.02)&(a>.05);need=np.maximum(need,np.where(z,floor-g,0));bad+=((g<-.0002)&(g>-.02)&(a>.05)).mean()
            log.append('%.1f'%(100*bad/len(frames)))
            if r==4:break
            lift=np.minimum(k@np.maximum(lift,(wide_k*(lift+need)[None]).max(1)),.006)*(a>0)
        U[s]+=n0*lift[:,None];print('straps under the skin in her stance: %s %%; lifted %.1f mm at most'%(' > '.join(log),1e3*lift.max()))
    h,_=gap(U[s]);at=0
    for m in suit:j=iv[at:at+len(m['P'])];m['P']=U[j].copy();m['WT']=UW[j].copy();at+=len(j)
    f=a>.5;print('straps drawn in: %d points, off the skin median %.1f > %.1f, 95%% %.1f > %.1f mm, under %.1f > %.1f %%'%(f.sum(),*(1e3*np.median(x[f]) for x in(h0,h)),*(1e3*np.percentile(x[f],95) for x in(h0,h)),*(100*(x[f]<-.0002).mean() for x in(h0,h))) if f.any() else 'straps all short')
