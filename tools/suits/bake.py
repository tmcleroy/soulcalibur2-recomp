# SPDX-License-Identifier: GPL-3.0-or-later
import numpy as np
from lib import dxt
import shrink,quick
ss=lambda x,a,b:(lambda t:t*t*(3-2*t))(np.clip((np.asarray(x,float)-a)/(b-a),0,1))
def bil(t,uv):
    h,w=t.shape[:2];x=uv[:,0]*w-.5;y=uv[:,1]*h-.5;i=np.floor(x).astype(int);j=np.floor(y).astype(int);a=(x-i)[:,None];b=(y-j)[:,None];g=lambda j,i:t[j%h,i%w]
    return (g(j,i)*(1-a)+g(j,i+1)*a)*(1-b)+(g(j+1,i)*(1-a)+g(j+1,i+1)*a)*b
@quick.memo
def paint(h,w,ms):
    S=np.zeros((h,w,3));C=np.zeros((h,w))
    for m in ms:
        uv=m[0]*[w,h]-.5
        for tr in np.asarray(m[1]):
            q=uv[tr];lo=np.floor(q.min(0)-1).astype(int);hi=np.ceil(q.max(0)+1).astype(int)
            if (hi-lo).max()>700:continue
            den=(q[1,1]-q[2,1])*(q[0,0]-q[2,0])+(q[2,0]-q[1,0])*(q[0,1]-q[2,1])
            if abs(den)<1e-6:continue
            X,Y=np.meshgrid(np.arange(lo[0],hi[0]+1),np.arange(lo[1],hi[1]+1));a=((q[1,1]-q[2,1])*(X-q[2,0])+(q[2,0]-q[1,0])*(Y-q[2,1]))/den;b=((q[2,1]-q[0,1])*(X-q[2,0])+(q[0,0]-q[2,0])*(Y-q[2,1]))/den;c=1-a-b
            e=1.0/np.sqrt(abs(den));k=(a>-e)&(b>-e)&(c>-e)
            near=np.where((a>=-1e-6)&(b>=-1e-6)&(c>=-1e-6),1.,.05)
            a,b,c=[np.clip(z,0,1) for z in(a,b,c)];s=a+b+c;f=(a[...,None]*m[2][tr[0]]+b[...,None]*m[2][tr[1]]+c[...,None]*m[2][tr[2]])/s[...,None]
            np.add.at(S,(Y[k]%h,X[k]%w),f[k]*near[k][:,None]);np.add.at(C,(Y[k]%h,X[k]%w),near[k])
    return S,C
def bake(skin,hosts,tint,A,reach=.07):
    """the body's tone goes into its textures; its point colours become the host's own at the joins, its material the host's"""
    hp=[];hl=[]
    for h in hosts:hp.append(h['P']);hl.append(np.asarray(h['col'],float)[:,:3].mean(1))
    hp=np.concatenate(hp);hl=np.concatenate(hl);key={tuple(np.round(p,4)):l for p,l in zip(hp,hl)};rp=[];rr=[]
    for m in skin:
        m['G']=m['vc'][:,:3]*tint
        for p,g in zip(m['P'],m['G']):
            l=key.get(tuple(np.round(p,4)))
            if l is not None:rp.append(p);rr.append(l/g.mean())
    rp=np.array(rp);rr=np.array(rr);rm=rr.mean();print('bake: join points',len(rr),'ratio %.2f..%.2f'%(rr.min(),rr.max()))
    for m in skin:
        d=np.sqrt(((m['P'][:,None]-rp[None])**2).sum(2));dm=d.min(1);g=np.exp(-(d**2-dm[:,None]**2)/(2*(.003+.4*dm[:,None])**2));r=(g@rr)/g.sum(1);w=1-ss(dm,0,reach);m['L']=np.clip(m['G'].mean(1)*(r*w+rm*(1-w)),.05,1);m['F']=m['G']/m['L'][:,None]
    new={}
    for t in sorted({m['texi'] for m in skin}):
        ms=[m for m in skin if m['texi']==t and len(m['T'])];h,w=ms[0]['tex'].shape[:2] if ms else (0,0)
        if not ms:continue
        S,C=paint(h,w,[(m['UV'],m['T'],m['F']) for m in ms])
        F=np.where(C[...,None]>0,S/np.maximum(C,1e-9)[...,None],0);have=C>0
        for _ in range(12):   # spread into the unused texels round it
            if have.all():break
            q=np.zeros_like(F);n=np.zeros((h,w))
            for dy,dx in((0,1),(0,-1),(1,0),(-1,0)):q+=np.roll(F*have[...,None],(dy,dx),(0,1));n+=np.roll(have,(dy,dx),(0,1))
            k=~have&(n>0);F[k]=q[k]/n[k][:,None];have|=k
        F[~have]=np.concatenate([m['F'] for m in ms]).mean(0)
        T=ms[0]['tex'].astype(float).copy();T[:,:,:3]=np.clip(T[:,:,:3]*F,0,255);b=shrink.enc(T);H,old,x=A['tex'][t]
        A['tex']=list(A['tex']);A['tex'][t]=((12,w,h)+tuple(H[3:]),b,x);dec=dxt(b,w,h,12);new[t]=(dec,F)
    er=[]
    for m in skin:
        if m['texi'] not in new:continue
        dec,F=new[m['texi']];f=bil(F,m['UV']);res=(m['F']/f);m['tex']=dec;m['vc']=np.repeat(np.clip(m['L']*np.where(np.abs(res.mean(1)-1)<.4,res.mean(1),1),.05,1)[:,None],3,1)
        k=[tuple(np.round(p,4)) in key for p in m['P']]
        if any(k):er.append(np.concatenate([res[k],m['vc'][k][:,:1]/np.array([key[tuple(np.round(p,4))] for p in m['P'][k]])[:,None]],1))
    er=np.concatenate(er);print('bake: at the joins texture off by %.1f%% mean %.1f%% worst, point colour off %.1f%% worst'%(100*np.abs(er[:,:3]-1).mean(),100*np.abs(er[:,:3]-1).max(),100*np.abs(er[:,3]-1).max()))
