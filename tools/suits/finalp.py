# SPDX-License-Identifier: GPL-3.0-or-later
import fitp as fit
from fitp import *
def rigid(char,slot,nodes=(1,8,9,10)):
    m=pack_parts(Olnk.open(ROOT).child(4).bytes(46+39*char+slot))[0];nb=struct.unpack_from('<I',m,0x24)[0]
    md=vmx.decode(m);_,_,ms=sc2(char,slot);o=[]
    for x,r in zip(md.meshes,ms):
        if r['skinned'] or x.material not in nodes:continue
        M=np.frombuffer(m,'<f4',16,nb+0x190*x.material+16).reshape(4,4).astype(float);Rr=M[:3,:3];Rr=Rr/np.linalg.norm(Rr,axis=1,keepdims=True)
        r['P']=r['P']@Rr+M[3,:3]*.1;r['N']=r['N']@Rr;r['two']=True;r['blend']=int(r['group']>0);o.append(r)
    print('rigid head pieces',[(r['i']) for r in o]);return o
def weld(ms):
    """one smooth set of normals over coincident vertices of every skin piece"""
    P=np.concatenate([m['P'] for m in ms]);G=np.zeros_like(P);O=np.concatenate([m['N'] for m in ms]);at=0
    for m in ms:
        a,b,c=(m['P'][m['T'][:,k]] for k in range(3));f=np.cross(b-a,c-a)
        ref=m['N'][m['T']].sum(1);s=np.sign((f*ref).sum(1).sum());f=f*(s or 1)
        for k in range(3):np.add.at(G,m['T'][:,k]+at,f)
        at+=len(m['P'])
    k=np.round(P/.0015).astype(int);_,inv=np.unique(k,axis=0,return_inverse=True);inv=inv.ravel();A=np.zeros((inv.max()+1,3));np.add.at(A,inv,G);n=A[inv];n/=np.linalg.norm(n,axis=1,keepdims=True)+1e-12
    at=0
    for m in ms:m['N']=n[at:at+len(m['P'])];at+=len(m['P'])
def make(suit,char=5,slot=0):
    ms,keep,body=build(suit,char,slot);skin=[m for m in body if not m['suit']];weld(skin)
    # near the neck cut, take Sophitia's own normals and tone at the nearest rim vertex
    nk=[m for m in keep if m['i']==18][0];rim=np.abs(nk['P'][:,1]-NECK)<.012;rp,rn=nk['P'][rim],nk['N'][rim]
    for m in skin:
        w=ss(m['P'][:,1],NECK-.045,NECK-.002)*(np.abs(m['P'][:,0])<.09)
        k=np.nonzero(w>0)[0]
        if len(k):
            j=((m['P'][k,None]-rp[None])**2).sum(2).argmin(1);m['N']=m['N'].copy();m['N'][k]=m['N'][k]*(1-w[k,None])+rn[j]*w[k,None]
    return ms,keep+rigid(char,slot),body
