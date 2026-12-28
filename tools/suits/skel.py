# SPDX-License-Identifier: GPL-3.0-or-later
from lib import *
import itertools
def ax(k,turn):
    a=2*np.pi*turn;c,s=np.cos(a),np.sin(a);R=np.eye(3);i,j=[(1,2),(2,0),(0,1)][k];R[i,i]=c;R[j,j]=c;R[i,j]=s;R[j,i]=-s;return R   # row vectors
def joints(char,slot=0):
    m=pack_parts(Olnk.open(ROOT).child(4).bytes(46+39*char+slot))[0];u=lambda o:struct.unpack_from('<I',m,o)[0]
    nj=struct.unpack_from('<H',m,0x12)[0];jb=u(0x40);o=[]
    for i in range(nj):
        b=jb+64*i;f=struct.unpack_from('<12f',m,b);s=u(b+0x2c)
        o.append(dict(name=m[s:m.index(b'\0',s)].decode('latin1'),par=(lambda v:-1 if v==255 else v)(m[b+0x3d]),q=np.array(f[:4]),t=np.array(f[4:7]),ang=np.array(f[8:11]),fr=struct.unpack_from('<f',m,b+0x30)[0],src=m[b+0x3b],tgt=m[b+0x3a],lim=m[b+0x3c],type=m[b+0x3f]))
    return o
def rest_local(a,order=(0,1,2)):
    R=np.eye(3)
    for k in order:R=R@ax(k,a[k])
    return R
if __name__=='__main__':
    js=joints(5);nm,J,_=sc2(5,0)
    for order in itertools.permutations(range(3)):
      for sg in(1,-1):
        e=[];G={}
        for i in range(21):
            p=js[i]['par'];L=rest_local(sg*js[i]['ang'],order)
            if p<0:
                if js[i]['name'] in J:G[i]=(L,J[js[i]['name']][0])
                else:G[i]=(L,None);continue
            elif p in G and G[p][1] is not None:G[i]=(L@G[p][0],js[i]['t']@G[p][0]+G[p][1])
            else:continue
            if js[i]['name'] in J:e.append((js[i]['name'],round(np.abs(G[i][0]-J[js[i]['name']][1]).max(),3),round(1e3*np.abs(G[i][1]-J[js[i]['name']][0]).max(),1)))
        print(order,sg,sum(x[1] for x in e),e[:21] if sum(x[1] for x in e)<.5 else '')
    print({k:v[0].round(3).tolist() for k,v in J.items() if k in('MUNE1','KOSHI','KATA_L','ASHI_L')})
