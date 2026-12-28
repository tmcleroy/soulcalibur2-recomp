# SPDX-License-Identifier: GPL-3.0-or-later
import sys,struct,numpy as np
np.seterr(all='ignore')
import os;S=os.path.dirname(os.path.abspath(__file__))
sys.path[:0]=[S,S+'/g']
import dxc,vmx
from olnk import Olnk,pack_parts
from PIL import Image
def dxt(b,w,h,fmt):
    bw,bh=max(1,(w+3)//4),max(1,(h+3)//4);st=8 if fmt==0xc else 16
    a=np.frombuffer(b[:bw*bh*st],'u1').reshape(bh*bw,st);c=a[:,st-8:]
    c0=c[:,0].astype(int)|c[:,1].astype(int)<<8;c1=c[:,2].astype(int)|c[:,3].astype(int)<<8
    r=lambda x:np.stack([(x>>11)*255/31,((x>>5)&63)*255/63,(x&31)*255/31,np.full(len(x),255.)],1)
    p0,p1=r(c0),r(c1);four=((c0>c1)|(fmt!=0xc))[:,None]
    p2=np.where(four,(2*p0+p1)/3,(p0+p1)/2);p3=np.where(four,(p0+2*p1)/3,0)
    P=np.stack([p0,p1,p2,p3],1);bits=c[:,4:8].copy().view('<u4')[:,0]
    ix=np.stack([(bits>>(2*k))&3 for k in range(16)],1)
    t=P[np.arange(len(P))[:,None],ix]
    if fmt==0xe:
        q=a[:,:8].copy().view('<u8')[:,0];t[:,:,3]=np.stack([((q>>np.uint64(4*k))&np.uint64(15)).astype(float)*17 for k in range(16)],1)
    if fmt==0xf:
        a0,a1=a[:,0].astype(float),a[:,1].astype(float);q=np.zeros(len(a),'u8')
        for k in range(6):q|=a[:,2+k].astype('u8')<<np.uint64(8*k)
        g=a0>a1;A=[a0,a1]+[np.where(g,((7-k)*a0+k*a1)/7,((5-k)*a0+k*a1)/5 if k<5 else (0 if k==5 else 255)) for k in range(1,7)]
        A=np.stack(A,1);jx=np.stack([((q>>np.uint64(3*k))&np.uint64(7)).astype(int) for k in range(16)],1);t[:,:,3]=A[np.arange(len(A))[:,None],jx]
    return t.reshape(bh,bw,4,4,4).transpose(0,2,1,3,4).reshape(bh*4,bw*4,4)[:h,:w]
# --- meshes are dicts: P (n,3), N, UV, T (m,3), tex (h,w,4) or None, name
def rest_bank(A):
    pos={2:np.zeros(3)}
    for b,p,o in A['hier']:pos[b]=pos[p]+o
    pos[30]=pos[8];pos[31]=pos[14];pos[15]=pos[2]
    return pos
def strip(ix):
    o=[]
    for i in range(len(ix)-2):
        a,b,c=ix[i:i+3]
        if a!=b and b!=c and a!=c:o.append((a,b,c) if i%2==0 else (b,a,c))
    return np.array(o,int).reshape(-1,3)
def doax(path):
    A=dxc.load(path);R=rest_bank(A)
    tx=[dxt(b,t[1],t[2],t[0]) if t[0] in(12,14,15) else None for t,b,_ in A['tex']]
    out=[]
    for p in A['parts']:
        n=p['nv'];P=np.zeros((n,3));N=np.zeros((n,3));h=np.c_[p['pos'],np.ones(n)]
        for k,(b,O) in enumerate(p['binds']):
            w=p['w'][:,k:k+1] if k<p['w'].shape[1] else 0
            if len(p['binds'])==1:w=1
            P+=w*((h@O)[:,:3]+R[b]);N+=w*(p['nrm']@O[:3,:3])
        out.append(dict(P=P,N=N,UV=p['uv'],T=strip(p['idx']) if p['prim']==6 else p['idx'].reshape(-1,3),tex=tx[p['tex']] if p['tex']>=0 else None,
          bones=[b for b,_ in p['binds']],w=p['w'],flags=p['flags'],texi=p['tex'],i=p['i'],mat=p.get('mat')))
    return A,R,out
ROOT=os.environ.get('SC2_ROOT')
def sc2(char,slot,m=None):
    m=m or pack_parts(Olnk.open(ROOT).child(4).bytes(46+39*char+slot))[0]
    u=lambda o:struct.unpack_from('<I',m,o)[0];H=lambda o:struct.unpack_from('<H',m,o)[0]
    nj,jb=H(0x12),u(0x40);nm=[]
    for i in range(nj):
        o=u(jb+64*i+0x2c);nm.append(m[o:m.index(b'\0',o)].decode('latin1'))
    vb=u(0x18);tx={}
    for i in range(u(vb+8)):
        e=vb+24+36*i;w,h=struct.unpack_from('<2H',m,e+8);off,f=u(e+12),u(e+16)
        if f in(12,14,15):tx[e-4]=dxt(m[vb+off:],w,h,f)
        elif f==11:
            pal=np.frombuffer(m,'u1',1024,vb+u(vb+u(e-4))).reshape(256,4)[:,[2,1,0,3]].astype(float)
            X,Yy=np.meshgrid(np.arange(w),np.arange(h));sw=np.zeros((h,w),int);bit=0;lw,lh=w.bit_length()-1,h.bit_length()-1
            for k in range(10):
                if k<lw:sw|=((X>>k)&1)<<bit;bit+=1
                if k<lh:sw|=((Yy>>k)&1)<<bit;bit+=1
            tx[e-4]=pal[np.frombuffer(m,'u1',w*h,vb+off)[sw]]
    md=vmx.decode(m);recs=[]
    for g,(pf,c) in enumerate(zip((0x2c,0x30,0x34),struct.unpack_from('<3H',m,0xc))):
        recs+=[struct.unpack_from('<10I',m,u(pf)+r*0x28) for r in range(c)]
    out=[]
    for i,(x,r) in enumerate(zip(md.meshes,recs)):
        V={};L=[];T=[]
        for t in x.triangles:
            q=[]
            for v in t:
                k=(v.position,v.uv,v.normal)
                if k not in V:V[k]=len(L);L.append(v)
                q.append(V[k])
            T.append(q)
        if not L:continue
        te=[u(r[3]+8+4*k) for k in range(3)]
        out.append(dict(P=np.array([v.position for v in L]),N=np.array([v.normal for v in L]),UV=np.array([v.uv for v in L]),T=np.array(T),
          tex=tx.get(te[0]),col=np.array([[(v.colour>>s)&255 for s in(16,8,0,24)] for v in L])/255.,skin=[v.skin for v in L],group=x.group,i=i,skinned=bool(L[0].skin),mats=struct.unpack_from('<20f',m,r[3])))
    # stream-pose place of each joint, from influences
    A={}
    for o in out:
        if o['skinned']:
            for v,s in zip(o['P'],o['skin']):
                if len(s)==1 or max(f.weight for f in s)>.999:
                    f=max(s,key=lambda f:f.weight);A.setdefault(f.bone,[]).append((f.position,v))
    J={}
    for b,l in A.items():
        if len(l)<4:continue
        a=np.array([x[0] for x in l]);c=np.array([x[1] for x in l]);am,cm=a.mean(0),c.mean(0)
        U,s,Vt=np.linalg.svd((a-am).T@(c-cm));d=np.sign(np.linalg.det(U@Vt));R=U@np.diag([1,1,d])@Vt
        J[nm[b]]=(cm-am@R,R,np.abs(a@R+cm-am@R-c).max())
    return nm,J,out
def render(ms,view,W=900,H=1300,center=(0,.9,0),height=1.95,bg=(58,62,70),flat=False):
    """view: yaw degrees; 0 looks at the front (+z towards the viewer unless flipped)"""
    y=np.radians(view);Ry=np.array([[np.cos(y),0,np.sin(y)],[0,1,0],[-np.sin(y),0,np.cos(y)]])
    ss=2;W*=ss;H*=ss;s=H/height;Z=np.full((H,W),-1e9);I=np.tile(np.array(bg,float),(H,W,1))
    L=np.array([.35,.5,.8]);L/=np.linalg.norm(L)
    for blend in (0,1):
      for m in ms:
        if m.get('blend',0)!=blend or not len(m['T']):continue
        P=(m['P']-center)@Ry.T;N=m['N']@Ry.T;X=W/2+P[:,0]*s;Y=H/2-P[:,1]*s
        N=N/(np.linalg.norm(N,axis=1,keepdims=True)+1e-9);tex=m['tex']
        for t in m['T']:
            x,yv,z=X[t],Y[t],P[t,2]
            x0,x1=int(max(0,np.floor(x.min()))),int(min(W-1,np.ceil(x.max())));y0,y1=int(max(0,np.floor(yv.min()))),int(min(H-1,np.ceil(yv.max())))
            if x0>x1 or y0>y1:continue
            d=(yv[1]-yv[2])*(x[0]-x[2])+(x[2]-x[1])*(yv[0]-yv[2])
            if abs(d)<1e-9:continue
            gx,gy=np.meshgrid(np.arange(x0,x1+1)+.5,np.arange(y0,y1+1)+.5)
            a=((yv[1]-yv[2])*(gx-x[2])+(x[2]-x[1])*(gy-yv[2]))/d;b=((yv[2]-yv[0])*(gx-x[2])+(x[0]-x[2])*(gy-yv[2]))/d;c=1-a-b
            zz=a*z[0]+b*z[1]+c*z[2];zb=Z[y0:y1+1,x0:x1+1];M=(a>=-1e-6)&(b>=-1e-6)&(c>=-1e-6)&(zz>zb)
            if not M.any():continue
            w3=np.stack([a[M],b[M],c[M]],1);n=w3@N[t]
            sh=.52+.55*np.clip(np.abs(n@L) if m.get('two') else n@L,0,1)
            if tex is not None and not flat:
                uv=w3@m['UV'][t];hh,ww=tex.shape[:2]
                fx,fy=uv[:,0]*ww-.5,uv[:,1]*hh-.5;ix,iy=np.floor(fx).astype(int),np.floor(fy).astype(int);u_,v_=(fx-ix)[:,None],(fy-iy)[:,None]
                g=lambda i,j:tex[j%hh,i%ww]
                q=(g(ix,iy)*(1-u_)+g(ix+1,iy)*u_)*(1-v_)+(g(ix,iy+1)*(1-u_)+g(ix+1,iy+1)*u_)*v_
            else:q=np.tile(np.array(m.get('fc',(200,200,200,255)),float),(len(w3),1))
            col=np.clip(q[:,:3]*np.array(m.get('tint',(1,1,1)))*((w3@m['col'][t][:,:3]) if 'col' in m and len(m['col'])==len(m['P']) else 1)*sh[:,None]*((w3@m['vc'][t]) if 'vc' in m and len(m['vc'])==len(m['P']) else 1),0,255);al=q[:,3]/255
            jy,jx=np.nonzero(M);jy+=y0;jx+=x0
            if blend:
                k=al>.03;I[jy[k],jx[k]]=I[jy[k],jx[k]]*(1-al[k,None])+col[k]*al[k,None];k=al>.5;Z[jy[k],jx[k]]=zz[M][k]
            else:
                k=al>.4;I[jy[k],jx[k]]=col[k];Z[jy[k],jx[k]]=zz[M][k]
    return Image.fromarray(np.clip(I,0,255).astype('u1')).resize((W//ss,H//ss),Image.LANCZOS)
