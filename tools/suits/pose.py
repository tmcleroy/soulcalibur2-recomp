# SPDX-License-Identifier: GPL-3.0-or-later
import sys,finalp
from finalp import *
from motion import Bank,joints,rest_local,tracks,fk
np.seterr(all='ignore')
CHESTJ=('TITI','OPL1','OPR1','bast_','OPAI_')   # the chest's moving joints, named differently for each fighter
import os;CH=int(os.environ.get('CH','5'));js=joints(CH);NJ=len(js);ix={}
for i,j in enumerate(js):ix.setdefault(j['name'],i)
Y=np.array([[0,0,-1.],[0,1,0],[1,0,0]])
rest=fk(js,{},{19:np.array([0,1149.4,0])},1,2);REST={i:(R@Y,t@Y) for i,(R,t) in rest.items()}
def main(i):
    while i>20:
        i=js[i]['par']
        if i<0:return 1
    return i
MAIN=[main(i) for i in range(NJ)]
def aa(R):
    q=np.array([R[1,2]-R[2,1],R[2,0]-R[0,2],R[0,1]-R[1,0]]);n=np.linalg.norm(q);a=np.arctan2(n,np.trace(R)-1)
    return (q/n if n>1e-9 else np.array([1.,0,0])),a
def rot(v,a):
    x,y,z=v;K=np.array([[0,z,-y],[-z,0,x],[y,-x,0]]);return np.eye(3)+np.sin(a)*K+(1-np.cos(a))*K@K
def twist(R,ax):
    v,a=aa(R);t=2*np.arctan2(np.dot(v,ax)*np.sin(a/2),np.cos(a/2));return (t+np.pi)%(2*np.pi)-np.pi
def deltas(G):
    D={}
    for i in range(21):
        Rr,pr=REST[i];Rp,pp=G[i][0]@Y,G[i][1]@Y;D[i]=(Rr.T@Rp,pp-pr@(Rr.T@Rp))
    mv=lambda i,p:p@D[i][0]+D[i][1]
    out=[None]*NJ
    for i in range(NJ):
        j=js[i];ty=j['type'];n=j['name'];d=D[MAIN[i]]
        if i>20 and ty==9:
            a,b=j['src'],j['tgt'];v,an=aa(D[b][0]@D[a][0].T);R=rot(v,an*j['fr'])@D[a][0];p=REST[b][1];d=(R,mv(b,p)-p@R)
        elif i>20 and ty==7:d=D[j['src']]
        elif i>20 and ty in(4,5):
            base=n.split('__')[0];sd=base[-1]
            X=ix[n.split('__rot_')[1].rsplit('__',1)[0]] if ty==4 else ix[base.split('_')[0]+('_'+sd if sd in 'LR' else '')]
            pa=js[X]['par'];rel=D[X][0]@D[pa][0].T;axs=REST[X][0][0];p=REST[X][1]
            if ty==4 and n.endswith('z50'):v,an=aa(rel);R=rot(v,an*.5)@D[pa][0]
            elif ty==4:R=rot(REST[pa][0][0],twist(rel,REST[pa][0][0])*j['fr'])@D[pa][0]
            else:R=rot(axs,twist(rel,axs)*(j['fr']-1))@D[X][0]
            d=(R,mv(X,p)-p@R)
        out[i]=d
    return np.array([d[0] for d in out]),np.array([d[1] for d in out])
def prep(ms,ds,R):
    for m in ms:
        W=np.zeros((len(m['P']),NJ))
        if m['skinned']:
            for a,s in enumerate(m['skin']):
                for f in s:W[a,f.bone]+=f.weight
        else:W[:,3]=1
        m['WT']=W/np.maximum(W.sum(1,keepdims=True),1e-9)
    side=lambda b:'_L' if {16:1,20:-1}.get(b,R[b][0])>0 else '_R'   # (both collarbones start on her middle line: by number)
    B={2:'KOSHI',23:'MUNE1',0:'MUNE2',19:'KUBI',1:'ATAMA',15:'KOSHI',17:'ATAMA',21:'ATAMA'}
    for l,n in(((16,20),'SAKOTSU'),((8,14),'KATA'),((4,10),'UDE'),((5,11),'TE'),((6,12),'MOMO'),((7,13),'HIZA'),((3,9),'ASHI'),((18,22),'TSUMASAKI')):
        for b in l:B[b]=n+side(b)
    for b in(30,31):B[b]='KATA_RT'+side(b)+'__prot_x0'
    for m in ds:
        W=np.zeros((len(m['P']),NJ))
        for k,b in enumerate(m['bones']):W[:,ix[B[b]]]+=m['w'][:,k] if len(m['bones'])>1 and k<m['w'].shape[1] else (1 if len(m['bones'])==1 else 0)
        m['WT']=W
fit.prep=prep
def seams(keep,body):
    """near the neck and wrist cuts, take the weights Sophitia's own rim has"""
    P=np.concatenate([m['P'] for m in keep if m['skinned']]);W=np.concatenate([m['WT'] for m in keep if m['skinned']])
    for sel,dist,r in((np.abs(P[:,1]-NECK)<.004,lambda p:np.where(np.abs(p[:,0])<.09,NECK-p[:,1],9),.05),(np.abs(np.abs(P[:,0])-WR)<.004,lambda p:WR-np.abs(p[:,0]),.09)):
        rp,rw=P[sel],W[sel]
        for m in body:
            w=1-ss(dist(m['P']),0,r);k=np.nonzero(w>0)[0]
            if len(k):j=((m['P'][k,None]-rp[None])**2).sum(2).argmin(1);m['WT'][k]=m['WT'][k]*(1-w[k,None])+rw[j]*w[k,None]
def posed(ms,D,yaw=None):
    o=[]
    for m in ms:
        W=m['WT'];R=np.einsum('vj,jab->vab',W,D[0]);t=W@D[1];r=dict(m);r['P']=np.einsum('va,vab->vb',m['P'],R)+t;r['N']=np.einsum('va,vab->vb',m['N'],R);o.append(r)
    return o
def pick():
    B=Bank(CH);best={}
    def up(n,s,k,f,c):
        if n not in best or s>best[n][0]:best[n]=(s,k,f,c)
    for k in range(len(B.off)-1):
        I=B.info(k)
        if not I or I[3]&0x1bbffff!=0x1bbffff or I[2]&0x10000==0:continue
        try:F=B.frames(k)
        except Exception:continue
        for f in range(0,len(F),2):
            r,p,_=tracks(F[f],I[3]);G=fk(js,r,p,1,2);q=np.array([G[i][1] for i in range(21)])
            if q[3,1]<1.05 or q[:,1].min()>.25 or q[:,1].min()<0:continue
            a,b=q[15],q[19];c=(k,f,F[f])
            up('high kick',max(a[1],b[1]),k,f,F[f])
            if max(a[1],b[1])<.35:up('wide stance',np.hypot(*(a-b)[[0,2]]),k,f,F[f])
            up('arms overhead',min(q[7,1],q[11,1])-q[3,1],k,f,F[f])
            v=lambda x,y,z:np.dot(q[x]-q[y],q[z]-q[y])/np.linalg.norm(q[x]-q[y])/np.linalg.norm(q[z]-q[y])
            up('elbow bend',max(v(5,6,7),v(9,10,11)),k,f,F[f])
    I=B.info(0);best['fighting stance']=(0,0,0,B.frames(0)[0]);I=B.info(1);best['crouch']=(0,1,0,B.frames(1)[0]);return best
