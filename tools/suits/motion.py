# SPDX-License-Identifier: GPL-3.0-or-later
from skel import *
KIND=[18,19]+[2]*6+[6,2,2,2,6,2,2,2,6,2,2,2,6,2,2,20,21]
class Bank:
    def __init__(s,char,slot=28):
        s.b=pack_parts(Olnk.open(ROOT).child(4).bytes(46+39*char+slot))[1];n,_=struct.unpack_from('<2I',s.b);s.off=list(struct.unpack_from('<%dI'%n,s.b,8))+[len(s.b)]
    def info(s,k):
        o=s.off[k]
        if s.off[k+1]-o<0x1c:return None
        fr,cb,fl=struct.unpack_from('<HHI',s.b,o);mask,=struct.unpack_from('<Q',s.b,o+8);return fr,cb//2,fl,mask
    def frames(s,k,step=1):
        """key frames of motion k: list of channel arrays (every stored frame)"""
        o=s.off[k];fr,nc,fl,mask=s.info(k);n=(fr+3)//4 if fl&8 else (fr+1)//2 if fl&4 else fr
        out=[];pos=o+0x1c
        for bl in range((n+7)//8):
            pos+=struct.unpack_from('<h',s.b,o+0x1c+2*bl)[0]
            val=np.array(struct.unpack_from('<%dh'%nc,s.b,pos),int);out.append(val.copy())
            at=pos+2*nc;end=s.off[k+1];N=(end-at)*8;big=int.from_bytes(s.b[at:end]+b'\0'*4,'big');T=N+32
            p=0
            def bits(c):
                nonlocal p
                r=(big>>(T-p-c))&((1<<c)-1);p+=c;return r
            m=min(8,n-8*bl)
            if m<2:continue
            big=int.from_bytes(s.b[at:min(end,at+4096)]+b'\0'*4,'big');T=(min(end,at+4096)-at)*8+32
            L={}
            for sy in range(18):
                l=bits(4)
                if l:L.setdefault(l,[]).append(sy)
            mx=max(L);tab=[];code=0
            for l in range(mx,0,-1):
                for sy in L.get(l,[]):tab.append((code,l,sy));code+=1<<(mx-l)
            look=[None]*(1<<mx)
            for c,l,sy in tab:
                for q in range(c,min(c+(1<<(mx-l)),1<<mx)):look[q]=(l,sy)
            vel=np.zeros(nc,int);last=(0,0)
            for f in range(1,m):
                for c in range(nc):
                    l,sy=look[bits(mx)] or tab[-1][1:];p-=mx-l
                    if sy<=3:d=sy-2
                    else:
                        w=sy-2;v=bits(w);v=v-(1<<w) if v>>(w-1)==0 else v
                        d=v
                    vel[c]+=d;val[c]=(val[c]+vel[c]+32768)%65536-32768
                out.append(val.copy())
        return out
def quatR(q,sg):
    x,y,z,w=q;x,y,z=sg*x,sg*y,sg*z
    return np.array([[1-2*(y*y+z*z),2*(x*y+z*w),2*(x*z-y*w)],[2*(x*y-z*w),1-2*(x*x+z*z),2*(y*z+x*w)],[2*(x*z+y*w),2*(y*z-x*w),1-2*(x*x+y*y)]])
def tracks(ch,mask):
    c=0;rot={};pos={}
    for k,kd in enumerate(KIND):
        if not mask>>k&1:continue
        if kd in(2,):
            a,b,g=ch[c:c+3]*2*np.pi/65536;c+=3;v=np.array([np.cos(b)*np.cos(g),np.sin(g),-np.sin(b)*np.cos(g)]);rot[k-2]=np.r_[v*np.sin(a/2),np.cos(a/2)]
        elif kd==6:a=ch[c]*2*np.pi/65536;c+=1;rot[k-2]=np.array([0,0,np.sin(a/2),np.cos(a/2)])
        elif kd in(20,21):pos[kd]=ch[c:c+3]*1e-3;c+=3
        elif kd==19:pos[19]=ch[c:c+4]*1.;c+=4
    return rot,pos,c
def fk(js,rot,pos,sg=1,order=0):
    G={}
    for i in range(21):
        Q=quatR(rot[i],sg) if i in rot else np.eye(3);A=rest_local(js[i]['ang']);L=(A@Q if order==0 else Q@A if order==1 else Q) if i in rot else A;p=js[i]['par']
        G[i]=(L,pos[19][:3]*1e-3) if p<0 else (L@G[p][0],js[i]['t']@G[p][0]+G[p][1])
    return G
if __name__=='__main__':
    B=Bank(5);js=joints(5);np.set_printoptions(precision=2,suppress=True)
    for k in(0,1,2,5,10,20):
        I=B.info(k)
        if not I or not I[3]&0x1800000==0x1800000:print(k,I);continue
        F=B.frames(k);jump=np.abs(np.diff(np.array(F)[:,4:],axis=0));jump=np.minimum(jump,65536-jump).max(1);rot,pos,c=tracks(F[0],I[3]);print('motion',k,I[:2],hex(I[2]),'used',c,'frames',len(F),'max jump at block edges',jump[7::8][:6],'inside',jump[:7].max(),pos[19])
        for sg in(1,-1):
            for od in(2,):
                G=fk(js,rot,pos,sg,od);print('  ',sg,od,'head',G[3][1],'feet R',G[15][1],'L',G[19][1],'hands',G[7][1],G[11][1])
