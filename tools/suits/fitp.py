# SPDX-License-Identifier: GPL-3.0-or-later
from lib import *
from PIL import ImageDraw,ImageFont
NECK,WR=1.570,.664
ss=lambda x,a,b:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
def clip(m,ax,at,keep_above,absx=False):
    """cut a mesh at a plane, making new vertices on it"""
    P=m['P'];key=np.abs(P[:,0]) if absx else P[:,ax];d=(key-at)*(1 if keep_above else -1)
    P2,N2,U2,T2=list(m['P']),list(m['N']),list(m['UV']),[];W2=list(m['WT']);memo={}
    def cut(a,b):
        k=(min(a,b),max(a,b))
        if k not in memo:
            t=d[a]/(d[a]-d[b]);memo[k]=len(P2)
            for L in(P2,N2,U2,W2):L.append(L[a]+(L[b]-L[a])*t)
        return memo[k]
    for t in m['T']:
        i=[v for v in t if d[v]>=0]
        if len(i)==3:T2.append(list(t));continue
        if not i:continue
        poly=[]
        for a,b in((0,1),(1,2),(2,0)):
            a,b=t[a],t[b]
            if d[a]>=0:poly.append(a)
            if (d[a]>=0)!=(d[b]>=0):poly.append(cut(a,b))
        for k in range(1,len(poly)-1):T2.append([poly[0],poly[k],poly[k+1]])
    r=dict(m);r.update(P=np.array(P2),N=np.array(N2),UV=np.array(U2),T=np.array(T2,int).reshape(-1,3),WT=np.array(W2));return r
def sect(ms,ax,at,flt):
    o=[]
    for m in ms:
        d=m['P'][:,ax]-at
        for t in m['T']:
            for a,b in((0,1),(1,2),(2,0)):
                a,b=t[a],t[b]
                if d[a]*d[b]<0:
                    q=m['P'][a]+(m['P'][b]-m['P'][a])*d[a]/(d[a]-d[b])
                    if flt(q):o.append(q)
    return np.array(o)
def radial(ring,c,axes):
    q=ring[:,axes]-c;a=np.arctan2(q[:,1],q[:,0]);r=np.hypot(*q.T);B=np.linspace(-np.pi,np.pi,49)
    f=np.array([np.max(r[np.abs((a-b+np.pi)%(2*np.pi)-np.pi)<.16],initial=0) for b in B]);ok=f>0;f=np.interp(B,B[ok],f[ok])
    return lambda ang:np.interp(ang,B,f)
def warp(P):
    x,y,z=np.abs(P[:,0]),P[:,1],P[:,2];sg=np.where(P[:,0]<0,-1,1)
    Y=np.interp(y,[-.921,-.832,-.412,.008,.52,.6],[.072,.165,.585,.995,1.570,1.66])
    leg=1-ss(y,-.16,.03);tx=1.10*x;lx=.094+1.07*(x-.075);lx=lx-.01375*(1-np.clip(x/.045,0,1))*ss(y,-.17,-.11)
    X=tx*(1-leg)+lx*leg
    Z=(1.10*z+.036*ss(y,.1,.5))*(1-leg)+1.07*(z+.004)*leg
    ga=np.interp(x,[.124,.3,.622],[1.12,1.2,1.28])
    ax=np.interp(x,[0,.124,.373,.622,.8],[.052,.176,.458,.675,.86]);ay=1.500+ga*(y-.4265);az=ga*(z+.04)
    w=ss(x,.06,.17)*ss(y,.27,.38)
    return np.stack([sg*(X*(1-w)+ax*w),Y*(1-w)+ay*w,Z*(1-w)+az*w],1)
def normals(m,P0,P1):
    # carry the normals through the warp with its numeric gradient
    e=1e-3;G=np.stack([(warp(P0+np.eye(3)[k]*e)-warp(P0-np.eye(3)[k]*e))/(2*e) for k in range(3)],1)  # dP'/dk rows
    n=np.linalg.solve(G+np.eye(3)*1e-6,m['N'][:,:,None])[:,:,0];return n/(np.linalg.norm(n,axis=1,keepdims=True)+1e-9)
def build(suit,char=5,slot=0,match=True):
    nm,J,ms=sc2(char,slot);A,R,ds=doax(S+'/s%s.dxc'%suit)
    keep=[];prep(ms,ds,R)
    for m in ms:
        if not m['skinned']:continue
        m['two']=True;m['blend']=int(m['group']>0)
        if m['i'] in(0,1,15,16,31,35,36):keep.append(m)
        elif m['i']==2:
            a=clip(m,0,WR,True,absx=True);b=dict(m);b['T']=np.array([t for t in m['T'] if (np.abs(m['P'][t,0])<.3).all()]);keep+= [a,b]
        elif m['i']==18:neck=m;keep.append(clip(m,1,NECK,True))
    hand=[m for m in ms if m['i']==2]
    body=[m for m in ds if not set(m['bones'])<={1,17,21} and not set(m['bones'])<={5,11}]
    for m in body:
        P0=m['P'];m['P']=warp(P0);m['N']=normals(m,P0,m['P']);m['two']=bool(m['flags']&16);m['suit']=bool(m['flags']&16)
    skin=[m for m in body if not m['suit']]
    if match:
        near=lambda q:abs(q[0])<.075
        a=sect([neck],1,NECK,near);b=sect(skin,1,NECK-.004,near)
        ca=(a[:,[0,2]].min(0)+a[:,[0,2]].max(0))/2;cb=(b[:,[0,2]].min(0)+b[:,[0,2]].max(0))/2;fa,fb=radial(a,ca,[0,2]),radial(b,cb,[0,2])
        print('neck rim: centre off by %.1f mm, radius %.1f vs %.1f mm'%(1e3*np.hypot(*(ca-cb)),1e3*fa(np.linspace(-3,3,40)).mean(),1e3*fb(np.linspace(-3,3,40)).mean()))
        W=[]
        for s in(1,-1):
            p=sect(hand,0,s*(WR+.004),lambda q:True);q=sect(skin,0,s*(WR-.004),lambda q:q[1]>1.3);c1=(p[:,1:].min(0)+p[:,1:].max(0))/2;c2=(q[:,1:].min(0)+q[:,1:].max(0))/2
            W.append((s,c1,c2,radial(p,c1,[1,2]),radial(q,c2,[1,2])));print('wrist rim: centre off by %.1f mm'%(1e3*np.hypot(*(c1-c2))))
        for m in body:
            P=m['P'];w=ss(P[:,1],NECK-.065,NECK-.006)*(np.abs(P[:,0])<.09)
            q=P[:,[0,2]]-cb;an=np.arctan2(q[:,1],q[:,0]);t=ca+q*(fa(an)/fb(an))[:,None];P[:,[0,2]]+=(t-P[:,[0,2]])*w[:,None]
            for s,c1,c2,f1,f2 in W:
                w=ss(s*P[:,0],WR-.09,WR-.006);q=P[:,1:]-c2;an=np.arctan2(q[:,1],q[:,0]);t=c1+q*(f1(an)/f2(an))[:,None];P[:,1:]+=(t-P[:,1:])*w[:,None]
    # skin colour: the texels just above and just below the cut
    def tone(l,lo,hi):
        c=[]
        for m in l:
            k=(m['P'][:,1]>lo)&(m['P'][:,1]<hi)&(np.abs(m['P'][:,0])<.06)&(m['P'][:,2]>-.02)
            h,w=m['tex'].shape[:2];uv=m['UV'][k];c.append(m['tex'][(uv[:,1]*h).astype(int)%h,(uv[:,0]*w).astype(int)%w,:3])
        return np.median(np.concatenate(c),0)
    a,b=tone([neck],1.53,1.60),tone([m for m in skin],1.52,1.57);tint=a/b;print('skin tone: Sophitia',a.round(),'DOAXBV',b.round(),'tint',tint.round(3))
    out=[]
    for m in body:
        m=clip(m,1,NECK,False);
        if (np.abs(m['P'][:,0])>.5).any():m=clip(m,0,WR,False,absx=True)
        if not m['suit']:m['tint']=tuple(tint)
        out.append(m)
    return ms,keep,out
if __name__=='__main__':
    ms,keep,body=build(sys.argv[1] if len(sys.argv)>1 else '86')
    full=keep+body
    kw=dict(center=(0,.94,0),height=1.95)
    ims=[render([m for m in ms if m['skinned']],0,W=1240,H=1300,**kw),render(full,0,W=1240,H=1300,**kw),render(full,180,W=1240,H=1300,**kw)]
    o=Image.new('RGB',(3720,1300));[o.paste(x,(1240*i,0)) for i,x in enumerate(ims)];o.save(S+'/full.png')
    z=[render(full,v,W=900,H=900,center=(0,1.52,0),height=.62) for v in(0,40,90,180)]
    o=Image.new('RGB',(1800,1800));[o.paste(x,(900*(i%2),900*(i//2))) for i,x in enumerate(z)];o.save(S+'/neck.png')
