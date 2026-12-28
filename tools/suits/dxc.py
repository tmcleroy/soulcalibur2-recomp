# SPDX-License-Identifier: GPL-3.0-or-later
import struct,numpy as np
class C:
    def __init__(s,b):s.b=b;s.a=0
    def u(s,n=1):
        r=struct.unpack_from('<%dI'%n,s.b,s.a);s.a+=4*n;return r[0] if n==1 else r
    def f(s,*sh):
        n=int(np.prod(sh));r=np.frombuffer(s.b,'<f4',n,s.a).reshape(sh).astype(float);s.a+=4*n;return r
    def raw(s,n):
        r=s.b[s.a:s.a+n];s.a+=n;return r
def load(p):
    c=C(open(p,'rb').read());assert c.raw(4)==b'DXC1'
    v,nr,nt,np_=c.u(4);A={'v':v}
    A['rel']=[(c.u(),c.u(),c.f(4,4)) for _ in range(nr)]
    A['hier']=[(c.u(),c.u(),c.f(3)) for _ in range(c.u())]
    A['tex']=[]
    for _ in range(nt):
        t=c.u(9);A['tex'].append((t,c.raw(t[7]),c.raw(t[8])))
    A['parts']=[]
    for i in range(np_):
        h=c.u(8);p=dict(i=i,stride=h[0],fvf=h[1],prim=h[2],nv=h[3],ni=h[4],tex=struct.unpack('<i',struct.pack('<I',h[5]))[0],flags=h[6])
        p['binds']=[(c.u(),c.f(4,4)) for _ in range(h[7])]
        if v>=3:p['hasmat']=c.u();p['mat']=c.f(17)
        if v>=5:p['at']=c.u(3)
        if v>=4 and h[6]&4:
            c.f(4)
            if v>=6:c.f(9);c.f(3)
            c.f(h[3])
        raw=np.frombuffer(c.raw(h[3]*h[0]),'u1').reshape(h[3],h[0]) if h[3] else np.zeros((0,h[0]),'u1')
        F=raw.copy().view('<f4').astype(float)
        nw={1:0,3:1,4:2,5:3}[ (h[1]&0xe)>>1 ] if ((h[1]&0xe)>>1) in (1,3,4,5) else 0
        p['nw']=nw;p['pos']=F[:,:3];w=F[:,3:3+nw];at=3+nw
        p['w']=np.c_[w,1-w.sum(1)] if nw else np.ones((h[3],1))
        if h[1]&0x10:p['nrm']=F[:,at:at+3];at+=3
        if h[1]&0x40:at+=1
        p['uv']=F[:,at:at+2] if (h[1]>>8)&15 else None
        p['idx']=np.frombuffer(c.raw(h[4]*2),'<u2').astype(int)
        A['parts'].append(p)
    A['joints']=[]
    if v>=7:
        for _ in range(c.u()):
            j=dict(part=c.u(),a=c.u(),b=c.u());A['joints'].append(j);j['rest']=c.a;break
    return A
