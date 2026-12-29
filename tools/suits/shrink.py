# SPDX-License-Identifier: GPL-3.0-or-later
"""DXT1: encode with the best rounding of both end colours for each block (plain rounding tints smooth skin pink and green), and halve"""
import numpy as np,quick
from lib import dxt
_C=np.array([[(c>>k)&1 for k in range(6)] for c in range(64)])
@quick.hers
def enc(a):
    a=np.asarray(a,'f4');h,w,_=a.shape;B_=a[...,:3].reshape(h//4,4,w//4,4,3).transpose(0,2,1,3,4).reshape(-1,16,3);out=np.zeros((len(B_),2),'<u4');S=np.array([31,63,31],'f4')/255;M=np.array([31,63,31])
    for c in range(0,len(B_),2048):
        b=B_[c:c+2048];n=len(b);m=b.mean(1,keepdims=True);d=b-m;v=np.linalg.eigh(np.einsum('nki,nkj->nij',d,d).astype(float))[1][:,:,2].astype('f4');t=np.einsum('nki,ni->nk',d,v);r=(t.max(1)-t.min(1))/32
        e=lambda x:np.clip(m[:,0]+x[:,None]*v,0,255)*S
        e0,e1=np.floor(e(t.max(1)-r)+1e-4),np.floor(e(t.min(1)+r)+1e-4);best=np.full(n,np.inf);bi=np.zeros((n,16),int);bA=np.zeros(n,int);bB=np.zeros(n,int)
        for q in _C:
            x,y=np.minimum(e0+q[:3],M),np.minimum(e1+q[3:],M);X=(x[:,0].astype(int)<<11)|(x[:,1].astype(int)<<5)|x[:,2].astype(int);Y=(y[:,0].astype(int)<<11)|(y[:,1].astype(int)<<5)|y[:,2].astype(int);s=X<Y
            p0=np.where(s[:,None],y,x)/S;p1=np.where(s[:,None],x,y)/S;P=np.stack([p0,p1,(2*p0+p1)/3,(p0+2*p1)/3],1);D=(b*b).sum(2)[:,:,None]+(P*P).sum(2)[:,None]-2*b@P.transpose(0,2,1);ix=D.argmin(2);ix[X==Y]=0
            er=np.take_along_axis(D,ix[:,:,None],2)[:,:,0].sum(1);mean=np.take_along_axis(P,ix[:,:,None],1).mean(1)-m[:,0];g=mean-mean.mean(1,keepdims=True);er=er+16*(mean**2).sum(1)+32*(g**2).sum(1);k=er<best
            best[k]=er[k];bi[k]=ix[k];bA[k]=np.maximum(X,Y)[k];bB[k]=np.minimum(X,Y)[k]
        out[c:c+n,0]=bA|(bB<<16);out[c:c+n,1]=(bi.astype('u8')<<(2*np.arange(16,dtype='u8'))).sum(1).astype('u4')
    return out.tobytes()
def enca(a):
    """DXT5 alpha blocks: the ends are each block's extremes, eight levels between"""
    h,w=a.shape;v=a.reshape(h//4,4,w//4,4).transpose(0,2,1,3).reshape(-1,16).astype(int);hi,lo=v.max(1),v.min(1)
    L=np.stack([hi,lo]+[((7-i)*hi+i*lo)//7 for i in range(1,7)],1);ix=np.abs(L[:,:,None]-v[:,None]).argmin(1).astype('u8');ix[hi==lo]=0
    q=(ix<<(3*np.arange(16,dtype='u8'))).sum(1).astype('u8');return (hi.astype('u8')|(lo.astype('u8')<<np.uint64(8))|(q<<np.uint64(16))).astype('<u8')
def pair(alpha,colour):
    return np.stack([alpha,np.frombuffer(colour,'<u8')],1).astype('<u8').tobytes()
def cutout(h,b):
    """a see-through texture for cut-outs only: what is half clear becomes solid, holes and their soft edges stay"""
    f,w,ht=h[:3];assert f in(14,15);n=w*ht;a=dxt(b[:n],w,ht,f)[...,3].astype(float);a=np.clip((a-60)*4,0,255).round() if a.min()<62 or (a<92).mean()>.005 else a*0+255   # (thin all over, with no hole anywhere: 78's knit)
    return (15,w,ht)+tuple(h[3:]),pair(enca(a),np.frombuffer(b[:n],'<u8').reshape(-1,2)[:,1].tobytes())
def halve(h,b):
    f,w,ht=h[:3]
    if f!=12:
        n=w*ht;a=dxt(b[:n],w,ht,f).astype(float);k=a[...,3:]+.5;c=np.concatenate([a[...,:3]*k,k],2);s=(c[0::2,0::2]+c[1::2,0::2]+c[0::2,1::2]+c[1::2,1::2])/4;s[...,:3]/=s[...,3:];o=pair(enca(np.clip(s[...,3]-.5,0,255).round()),enc(s[...,:3]))
        return (15,w//2,ht//2)+tuple(h[3:]),o,np.abs(dxt(o,w//2,ht//2,15)[...,:3]-s[...,:3]).mean()
    assert f==12;a=dxt(b,w,ht,f);s=(a[0::2,0::2]+a[1::2,0::2]+a[0::2,1::2]+a[1::2,1::2])/4;o=enc(s);e=np.abs(dxt(o,w//2,ht//2,12)[...,:3]-s[...,:3]).mean();return (f,w//2,ht//2)+tuple(h[3:]),o,e
