# SPDX-License-Identifier: GPL-3.0-or-later
"""mark.py CH FILES...: (swimsuit.py install does it) what each point of a fitted model belongs to, told in its colour's alpha for the game's fit map: 0xFE cloth, 0xFD the XBV
body's skin, 0xFF the rest. By texture: one the fighter's own model has is hers (0xFF); of the others the body's come first, then the cloth."""
import os,sys,struct,hashlib
SIZE={12:.5,14:1,15:1,11:1}
def draws(m,every=False):
    u=lambda o:struct.unpack_from('<I',m,o)[0];bx=u(0x18);o=[]
    for k in range(sum(struct.unpack_from('<3H',m,0xc))):
        q=struct.unpack_from('<10I',m,u(0x2c)+0x28*k)
        if not every and (not q[0]&4 or q[1]<4):continue
        t=u(q[3]+8)
        if not t:continue
        e=struct.unpack_from('<9I',m,t);w,h=e[3]&0xffff,e[3]>>16;n=int(w*h*SIZE.get(e[5],1));o.append((k,q,hashlib.md5(m[bx+e[4]:bx+e[4]+n]).hexdigest()))
    return o
def own(ch):
    from pose import pack_parts,Olnk,ROOT
    return {x[2] for s in (0,1,2) for x in draws(pack_parts(Olnk.open(ROOT).child(4).bytes(46+39*ch+s))[0],True)}
def mark(m,ch,hers):
    """m (a bytearray) with its points marked; how many of each"""
    import numpy as np
    n={0xfd:0,0xfe:0,0xff:0}
    for k,q,h in draws(m):
        v=0xff if h in hers else 0xfd if k<{2:19,5:12,15:17,1:17,8:25,6:15}[ch] else 0xfe   # (the maker puts the body in before the cloth)
        i=np.unique(np.frombuffer(m,'<u2',q[1],q[4]));a=np.frombuffer(m,'u1');a[q[5]+12*i.astype(int)+3]=v;n[v]+=len(i)
    return n
if __name__=='__main__':
    ch=int(sys.argv[1]);H=own(ch)
    for f in sys.argv[2:]:print(f.split('/')[-1],{'%x'%k:v for k,v in mark(bytearray(open(f,'rb').read()),ch,H).items()})
