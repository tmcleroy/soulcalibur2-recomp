# SPDX-License-Identifier: GPL-3.0-or-later
from lib import dxt as lib_dxt
"""mk.py: CH=5|2 -> one fighter's costume model with a DOAXBV body. Writes new<CH>.vmx, b<CH>.pkl, prints checks."""
import os,sys
CHN=int(os.environ.get('CH','5'))
from pose import *
from restfit import solve
import bend,writevmx,fitp,pickle
from writevmx import write
C={5:dict(suit=os.environ.get('SUIT','s25'),keep=(0,1,15,16,31,35,36),part={2:lambda P:P[:,0]*0>1},hand=2,neck=18,NECK=1.570,WR=.664,nodes=(1,8,9,10),tone=(1.53,1.60)),
   2:dict(suit=os.environ.get('SUIT','r_leifang'),keep=(0,2,4,5,7,10,45,46,47,48),part={3:lambda P:abs(P[:,0])>.6,8:lambda P:abs(P[:,0])>.6,9:lambda P:abs(P[:,0])>.4},hand=17,neck=1,NECK=1.578,WR=.41,nodes=(3,4,7,9,14,15,16),tone=(1.575,1.63)),
   # Cassandra: her first costume's head, and the bare hands of her third (HANDS: costume, piece)
   15:dict(suit=os.environ.get('SUIT','suits/leifang_25'),keep=(1,3,8,9,10,39,41),part={},hand=2,HANDS=(2,2),neck=1002,NECK=1.556,WR=.664,nodes=(2,5,6,7),own=(15,16,18),tone=(1.572,1.60)),
   # Mina: her first costume's head, earrings and braid, the bare hands of her second
   1:dict(suit=os.environ.get('SUIT','suits/leifang_25'),keep=(1,2,3,4,7,8,22,56,57,58,59,60,61),part={},hand=8,HANDS=(1,8),NECKS=(1,7),neck=1007,NECK=1.578,CUT=((-.06,1.566),(.012,1.566),(.021,1.563),(.026,1.555),(.030,1.550),(.036,1.545),(.042,1.540),(.048,1.537),(.06,1.536)),WR=.678,nodes=(4,5,13,14,15,16,17),own=(9,10,17,19),SKIN=(0,9),tone=(1.545,1.60)),
   # Xianghua: all from her first costume, whose one skin piece has the neck and the hands
   8:dict(suit=os.environ.get('SUIT','suits/leifang_25'),keep=(0,5,9,11,12,13,22,23),part={},hand=4,HANDS=(0,4),neck=1004,NECK=1.558,WR=.641,nodes=(3,4,5,6,7),own=(1,2,4),SKIN=(0,4),tone=(1.568,1.60)),
   # Ivy: Helena's body; her first costume's head and neck. No costume of hers has bare hands: Cassandra's, at Ivy's wrists and in her colour
   6:dict(suit=os.environ.get('SUIT','suits/helena_25'),keep=(0,5,7,8,9,53,54,55,56,57,58),part={},hand=2,HANDS=(2,2,15),neck=1,NECK=1.578,CUT=((-.065,1.586),(-.056,1.584),(-.02,1.576),(.009,1.570),(.029,1.570),(.036,1.568),(.046,1.562),(.052,1.555)),VMAX=.957,WR=.713,nodes=(3,17,18,19),own=(10,),SKIN=(0,1),tone=(1.575,1.61))}[CHN]
BARE=CHN!=2   # bare hands: the arm's skin goes on to the wrist (Taki's stops under her bracers)
def joint_rest(ch):
    js_=joints(ch);return {js_[i]['name']:t@Y for i,(R,t) in fk(js_,{},{19:np.array([0,1149.4,0])},1,2).items() if i<21}
CHEST=float(os.environ.get('CHEST','.3'));TAG=os.environ.get('TAG','');NECK,WR=C['NECK'],C['WR'];fitp.NECK=NECK;fitp.WR=WR;NECK=1.578 if CHN==2 else NECK;w0=fitp.warp;SL=.18 if CHN==2 or 'CUT' in C else 0.;GAP=.012
if CHN==5:warp=w0
elif CHN!=2:
    _r5=joint_rest(5);_r=joint_rest(CHN);_n=('ASHI_L','HIZA_L','MOMO_L','MUNE1','MUNE2','KATA_L','ATAMA');_a=[_r5[k][1] for k in _n];_b=[_r[k][1] for k in _n];_xa=[0,.05]+[_r5[k][0] for k in('SAKOTSU_L','KATA_L','UDE_L','TE_L')];_xb=[0,.05]+[_r[k][0] for k in('SAKOTSU_L','KATA_L','UDE_L','TE_L')]
    _a=[_a[0]-1]+_a+[_a[-1]+1];_b=[_b[0]-1]+_b+[_b[-1]+1];_xa+=[_xa[-1]+1];_xb+=[_xb[-1]+1];_hp=_r['MOMO_L'][0]-_r5['MOMO_L'][0]
    def warp(P):   # Sophitia's joint places to this fighter's
        q=w0(P);x,y=np.abs(q[:,0]),q[:,1];sg=np.where(q[:,0]<0,-1,1);X=np.where(y>1.3,np.interp(x,_xa,_xb),x+_hp*(1-ss(y,.93,1.05))*np.clip(x/.05,0,1));return np.stack([sg*X,np.interp(y,_a,_b),q[:,2]],1)
else:
    def warp(P):   # Sophitia's joint places to Taki's
        q=w0(P);x,y,z=np.abs(q[:,0]),q[:,1],q[:,2];sg=np.where(q[:,0]<0,-1,1)
        Y=np.interp(y,[.03,.072,.19,.585,.999,1.149,1.272,1.501,1.563,1.66,1.8],[-.045,.002,.129,.549,.989,1.149,1.276,1.511,1.576,1.675,1.82])
        X=np.where(y>1.3,np.interp(x,[0,.05,.094,.176,.458,.675,.9],[0,.05,.097,.181,.472,.695,.92]),x+.006*(1-ss(y,.93,1.05))*np.clip(x/.05,0,1))
        return np.stack([sg*X,Y,z*np.where(y<.15,1.06,1)],1)
fitp.warp=warp
def premap(P,R):
    """a girl with other joint places -> Helena's, which warp() was made for"""
    H={3:-.831,7:-.412,6:.008,23:.12,0:.235,8:.425,19:.499,1:.559};k=[3,7,6,23,0,8,19,1];a=[R[b][1] for b in k];b=[H[q] for q in k]
    a=[a[0]-1]+a+[a[-1]+1];b=[b[0]-1]+b+[b[-1]+1];q=P.copy();q[:,1]=np.interp(P[:,1],a,b);x=np.abs(P[:,0])
    X=np.interp(x,[0,.075,R[8][0],R[4][0],R[5][0],R[5][0]+1],[0,.075,.124,.373,.622,1.622]);w=ss(P[:,1],.2,.3);q[:,0]=np.sign(P[:,0])*(x*(1-w)+X*w)
    if BARE:q[:,2]+=(-.040-R[8][2])*ss(q[:,1],.1,.4)   # warp() has Helena's shoulders 40 mm back: without this the arms and ribs stand 24 mm in front of their joints (not Taki: approved as she is)
    return q
def edges_on(m,ax,at,side):
    on=np.abs(m['P'][:,ax]-at)<1e-6;o=[]
    from collections import Counter
    _,inv=np.unique(np.round(m['P'],6),axis=0,return_inverse=True);inv=inv.ravel()
    for t in m['T']:
        for a,b in((0,1),(1,2),(2,0)):
            a,b=t[a],t[b]
            if on[a] and on[b] and inv[a]!=inv[b] and side(m['P'][a]) and side(m['P'][b]):o.append((a,b))
    return o
def ring(ms,ax,at,side,c):
    """rim edges of a cut, as (angle0, angle1, mesh, v0, v1), counter-clockwise, sorted"""
    oa=[k for k in range(3) if k!=ax];L=[]
    for n,m in enumerate(ms):
        for a,b in edges_on(m,ax,at,side):
            g=[np.arctan2(*(m['P'][v][oa]-c)[::-1]) for v in(a,b)];d=(g[1]-g[0]+np.pi)%(2*np.pi)-np.pi
            if d<0:a,b,g,d=b,a,g[::-1],-d
            L.append((g[0],g[0]+d,n,a,b))
    return sorted(L)
def clean(L):
    """one edge for each stretch of angle (a rim shared by two layers would list it twice)"""
    o=[];end=None
    for e in L:
        if end is None or e[0]>end-1e-3:o.append(e);end=e[1]
    return o
def zipper(skin,uncut,host,ax,at,sgn,side):
    """close the band between the body (cut GAP short) and the host's own rim, sharing the host's rim vertices exactly"""
    oa=[k for k in range(3) if k!=ax];hp=np.array([m['P'][v] for m in host for e in edges_on(m,ax,at,side) for v in e]);c=(hp[:,oa].min(0)+hp[:,oa].max(0))/2
    H=clean(ring(host,ax,at,side,c));B=clean(ring(skin,ax,at-sgn*GAP,side,c));U=ring(uncut,ax,at,side,c)
    assert len(H)>5 and len(B)>5,(len(H),len(B))
    add={n:dict(P=[],N=[],UV=[],WT=[],T=[],memo={}) for n in range(len(skin))}
    def hv(n,hm,v):
        A=add[n];k=(hm,v)
        if k in A['memo']:return A['memo'][k]
        p=host[hm]['P'][v];best=None
        for _,_,un,a,b in U:
            if un!=n:continue
            pa,pb=uncut[un]['P'][a],uncut[un]['P'][b];d=pb-pa;t=np.clip((p-pa)@d/(d@d+1e-12),0,1);q=np.linalg.norm(pa+d*t-p)
            if best is None or q<best[0]:best=(q,uncut[un]['UV'][a]*(1-t)+uncut[un]['UV'][b]*t)
        if best is None:j=((skin[n]['P']-p)**2).sum(1).argmin();best=(0,skin[n]['UV'][j])
        i=len(skin[n]['P'])+len(A['P']);A['P'].append(p);A['N'].append(host[hm]['N'][v]);A['UV'].append(best[1]);A['WT'].append(host[hm]['WT'][v]);A.setdefault('col',[]).append(host[hm]['col'][v] if v<len(host[hm]['col']) else host[hm]['colx'][v]);A['memo'][k]=i;return i
    def sv(n,hm,v):   # a strip hidden behind the host's skin, so no background shows through the join
        A=add[n];k=('s',hm,v)
        if k not in A['memo']:
            j=hv(n,hm,v)-len(skin[n]['P']);q=np.array(A['P'][j],float);nn=np.array(A['N'][j],float);nn/=np.linalg.norm(nn);q=q-nn*.0015;q[ax]+=sgn*.004;A['memo'][k]=len(skin[n]['P'])+len(A['P'])
            for f,val in(('P',q),('N',A['N'][j]),('UV',A['UV'][j]),('WT',A['WT'][j]),('col',A['col'][j])):A[f].append(val)
        return A['memo'][k]
    # walk both rims by angle
    ev=sorted([(e[0],0,i) for i,e in enumerate(B)]+[(e[0],1,i) for i,e in enumerate(H)]);bi=len(B)-1;hi=len(H)-1;nt=0
    for g,k,i in ev:
        if k==0:   # a body edge begins: triangle to the host vertex we stand on
            bi=i;n=B[bi][2];h=H[hi];add[n]['T'].append([B[bi][3],B[bi][4],hv(n,h[2],h[4])])
        else:      # a host edge begins: triangle to the body vertex we stand on
            o=H[hi];hi=i;n=B[bi][2];h=H[hi]
            if np.linalg.norm(host[o[2]]['P'][o[4]]-host[h[2]]['P'][h[3]])>1e-5:add[n]['T'].append([hv(n,o[2],o[4]),hv(n,h[2],h[3]),B[bi][4]]);print('  bridged %.1f mm at'%(1e3*np.linalg.norm(host[o[2]]['P'][o[4]]-host[h[2]]['P'][h[3]])),host[h[2]]['P'][h[3]].round(3))
            add[n]['T'].append([hv(n,h[2],h[3]),hv(n,h[2],h[4]),B[bi][4]]);a_,b_,c_,d_=hv(n,h[2],h[3]),hv(n,h[2],h[4]),sv(n,h[2],h[3]),sv(n,h[2],h[4]);add[n]['T']+=[[b_,a_,c_],[b_,c_,d_]]
        nt+=1
    for n,A in add.items():
        m=skin[n]
        if not A['P'] and not A['T']:continue
        o=len(m['P']);m['P']=np.r_[m['P'],A['P']] if A['P'] else m['P'];
        for f in('N','UV','WT'):m[f]=np.r_[m[f],A[f]] if A['P'] else m[f]
        m['T']=np.r_[m['T'],np.array(A['T'],int)];fx=m.setdefault('fix',{})
        for j in range(len(A['P'])):fx[o+j]=(A['WT'][j],A['N'][j],A['col'][j])
    print('  zipped',nt,'triangles; host rim',len(H),'body rim',len(B),'arc covered %.2f %.2f'%(sum(e[1]-e[0] for e in H)/2/np.pi,sum(e[1]-e[0] for e in B)/2/np.pi))
def clipc(m,*a,**k):
    """clip that carries the vertex colours too"""
    q=dict(m);n=len(m['P']);q['WT']=np.c_[m['WT'],m['col']];r=clip(q,*a,**k);r['col']=r['WT'][:,-4:];r['WT']=r['WT'][:,:-4];r['orig_n']=n;return r
RZ=RY=None
XW=os.environ.get('XW')=='1'   # XBV's own bone weights at the shoulders
ORIG=os.environ.get('ORIG')=='1'   # XBV's own chest, shoulders, collarbone and neck, not reshaped
if os.environ.get('NK'):NECK=float(os.environ['NK']);fitp.NECK=NECK
def rimof(m):   # height of the neck's open lower edge, front to back
    global RZ,RY
    if 'CUT' in C:RZ,RY=np.array(C['CUT']).T;return   # (just under the jaw, where her neck piece ends)
    P=m['P'];_,iv=np.unique(np.round(P,5),axis=0,return_inverse=True);iv=iv.ravel();E={}
    for t in m['T']:
        for a,b in((0,1),(1,2),(2,0)):
            if iv[t[a]]!=iv[t[b]]:E.setdefault(tuple(sorted((iv[t[a]],iv[t[b]]))),[]).append((t[a],t[b]))
    v=[e[0] for e in E.values() if len(e)==1];q=np.array([P[a]*(1-f)+P[b]*f for a,b in v for f in np.linspace(0,1,9)]);q=q[(q[:,1]<1.579-.25*np.maximum(q[:,2],0))&(np.abs(q[:,0])<.07)]
    RZ=np.linspace(-.06,.055,24);RY=np.array([max([y for y,z in q[:,1:] if abs(z-c)<.006] or [np.nan]) for c in RZ]);k=np.isfinite(RY);RY=np.interp(RZ,RZ[k],RY[k]);RY=np.convolve(np.pad(RY,2,'edge'),np.ones(5)/5,'valid');RY=np.array([max(RY[i],0) for i in range(len(RY))]);print('neck rim z:height',dict(zip(RZ[::3].round(3),RY[::3].round(4))))
def shw(P):return ss(P[:,1],1.44 if 'CUT' in C else 1.485,1.54)*(1-ss(np.abs(P[:,0]),.09,.14))
def shear(P):   # Taki's neck ends on a slant: level it for the cut
    q=P.copy();q[:,1]+=(1.5755-np.interp(P[:,2],RZ,RY))*shw(P);return q
def unshear(P):
    q=P.copy()
    for _ in range(40):q[:,1]=P[:,1]-(1.5755-np.interp(P[:,2],RZ,RY))*shw(q)
    return q
def turn(N,P0,P1,T):
    """the game's own normals, turned by as much as the surface turned; never past sideways, so no triangle ends up inside out"""
    _,iv=np.unique(np.round(P0,5),axis=0,return_inverse=True);iv=iv.ravel();T=np.asarray(T);un=lambda v:v/(np.linalg.norm(v,axis=1,keepdims=True)+1e-12);f0=np.cross(P0[T[:,1]]-P0[T[:,0]],P0[T[:,2]]-P0[T[:,0]]);sg=np.where((f0*N[T].sum(1)).sum(1)<0,-1.,1.)[:,None]
    def geo(P):
        f=np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]])*sg;g=np.zeros((iv.max()+1,3))
        for k in range(3):np.add.at(g,iv[T[:,k]],f)
        return un(g)[iv]
    n=un(N);q=un(n+geo(P1)-geo(P0));bad=(q*n).sum(1)<.3;q[bad]=n[bad];return q
def own_shape(ms,ds,skin,k,rib,s=.022):
    """the fighter's own proportions, the DOAXBV body's detail: the front of the chest moves by the difference between the two bodies, blurred
    over 2 cm so creases, collarbone and suit fit ride on it; the ribs under it take part of her width"""
    own=[m for m in ms if m['skinned'] and m['i'] in((2,6,11,12,14,18) if CHN==2 else (4,6,12,13,14,18) if CHN==5 else C['own'])];h=.006;X=np.arange(0,.25,h);Y=np.arange(1.16,1.58,h);B=np.array([(a,b,8-a-b) for a in range(9) for b in range(9-a)])/8.
    def surf(l):
        q=np.concatenate([np.einsum('kc,tcx->tkx',B,m['P'][m['T']]).reshape(-1,3) for m in l]);i=np.round(np.abs(q[:,0])/h).astype(int);j=np.round((q[:,1]-Y[0])/h).astype(int);o=(i<len(X))&(j>=0)&(j<len(Y))&(q[:,2]>-.02);Z=np.full((len(Y),len(X)),-9.);np.maximum.at(Z,(j[o],i[o]),q[o,2])
        w=np.array([np.abs(q[(np.abs(q[:,1]-y)<h)&(np.abs(q[:,0])<.2),0]).max(initial=0) for y in Y]);return Z,w
    (a,wa),(b,wb)=surf(own),surf(skin);ok=(a>0)&(b>0);D=np.where(ok,a-b,0);g=np.exp(-(np.arange(-12,13)*h/s)**2/2)
    def blur(F):
        F=np.concatenate([F[:,12:0:-1],F],1);F=np.apply_along_axis(lambda v:np.convolve(v,g,'same'),0,F);return np.apply_along_axis(lambda v:np.convolve(v,g,'same'),1,F)[:,12:]
    D=blur(D)/np.maximum(blur(ok*1.),.15*g.sum()**2)
    r=np.where((wa>0)&(wb>0),np.clip(wa/np.maximum(wb,1e-3)-1,0,.4),0);r=np.convolve(np.pad(r,6,'edge'),np.ones(13)/13,'valid')
    print('own shape: chest moved %.0f..%.0f mm; ribs widened %.0f%% at most'%(1e3*k*D[(Y>1.3)&(Y<1.5)][:,X<.16].min(),1e3*k*D[(Y>1.3)&(Y<1.5)][:,X<.16].max(),100*rib*r[(Y>1.24)&(Y<1.33)].max()))
    for m in ds:
        P0=m['P'];P=P0.copy();x=np.abs(P[:,0]);y=P[:,1];u=np.clip(x/h,0,len(X)-1.001);v=np.clip((y-Y[0])/h,0,len(Y)-1.001);i,j=u.astype(int),v.astype(int);u-=i;v-=j
        d=D[j,i]*(1-u)*(1-v)+D[j,i+1]*u*(1-v)+D[j+1,i]*(1-u)*v+D[j+1,i+1]*u*v
        P[:,2]+=k*d*ss(P[:,2],-.03,.05)*(1-ss(x,.15,.24))*ss(y,1.22,1.31)*(1-ss(y,1.49,1.545))
        P[:,0]*=1+rib*np.interp(y,Y,r)*ss(y,1.17,1.26)*(1-ss(y,1.29,1.36))*(1-ss(x,.17,.24));m['P']=P;m['N']=turn(m['N'],P0,P,m['T'])
def neckclip(m,at):
    """the body without its neck above the cut. Where the cut is low (Mina, levelled), the tops of the shoulders may be higher than it: they stay"""
    if 'CUT' not in C:return clip(m,1,at,False)
    far=np.abs(m['P'][m['T'],0]).min(1)>.12;a=clip(dict(m,T=m['T'][~far]),1,at,False);n=len(m['P']);assert np.allclose(a['P'][:n],m['P']);a['T']=np.concatenate([np.asarray(a['T']).reshape(-1,3),m['T'][far]]).astype(int);return a
def hue(m,sel):
    """a piece's mean colour where sel holds: its picture at each corner, by its corner colours"""
    k=sel(m['P'])[m['T']].all(1);v=np.unique(m['T'][k]);h,w=m['tex'].shape[:2];uv=m['UV'][v];t=np.asarray(m['tex'],float)[(uv[:,1]*h).astype(int)%h,(uv[:,0]*w).astype(int)%w,:3];return (t*np.array(m['col'],float)[v,:3]).mean(0)
def lent(slot,i,who=CHN):
    """bare hands from another of her costumes: weights to the joints of the same name, their picture kept for write()"""
    n0=[j['name'] for j in js];nm,J,ms=sc2(who,slot);h=[m for m in ms if m['i']==i][0];W=np.zeros((len(h['P']),NJ))
    if who!=CHN:
        d=joint_rest(CHN)['TE_L']-joint_rest(who)['TE_L'];h['P']=h['P']+np.where(h['P'][:,:1]<0,[[-d[0],d[1],d[2]]],[d])
        own=[m for m in sc2(CHN,C['SKIN'][0])[2] if m['i']==C['SKIN'][1]];q=hue(own[0],lambda P:np.abs(P[:,0])>.13)/hue(h,lambda P:np.abs(P[:,0])>WR+.02);print('lent hands coloured',q.round(3));h['tex']=np.array(h['tex'],float);h['tex'][...,:3]*=q
    x=np.abs(h['P'][h['T'],0]);hh=dict(h,T=h['T'][x.min(1)>WR-.04]) if x.max()>WR else None;nk=dict(h,T=h['T'][(x.max(1)<.12)&(h['P'][h['T'],1].min(1)>1.45)]);h['T']=np.concatenate([q['T'] for q in(hh,nk) if q])
    for a in np.unique(h['T']):
        for f in h['skin'][a]:
            b=n0.index(nm[f.bone]) if nm[f.bone] in n0 else None;assert b is not None,'no such joint: '+nm[f.bone];W[a,b]+=f.weight
    h['WT']=W/np.maximum(W.sum(1,keepdims=True),1e-9);h['skin']=();h['P0']=h['P'];h['i']=1000+i;h['two']=True;h['blend']=0;h['group']=0;return hh and clipc(dict(h,T=hh['T']),0,WR,True,absx=True),dict(h,T=nk['T'])
def lend(keep,body,A):
    """the lent hands join the new pieces: the fighter's first costume has no such piece or picture"""
    import shrink
    for h in [m for m in keep if m['i']>=1000]:
        keep[:]=[m for m in keep if m is not h];t=len(A['tex']);im=np.clip(h['tex'],0,255);A['tex'].append(((12,im.shape[1],im.shape[0])+tuple(A['tex'][0][0][3:]),shrink.enc(im[...,:3]),A['tex'][0][2]));body.append(dict(h,suit=False,texi=t,tint=(1.,1.,1.),vc=np.array(h['col'],float)[:,:3]))
def samebones(keep,body):
    """at the neck a point of the new skin or of a lent neck that lies on one of the head's own pieces takes that one's joints; then the new skin the lent
    neck's: or the nape opens when she turns (Mina 11 mm, Cassandra 7 mm). The mouth keeps its own"""
    near=lambda P:(P[:,1]>1.45)&(P[:,1]<1.64)&(np.abs(P[:,0])<.10);n=0;far=0.
    def take(src,dst):
        nonlocal n,far
        A=[(m['P'][u],m['WT'][u]) for m in src for u in [np.unique(m['T'])] if len(u)];A=[(p[near(p)],w[near(p)]) for p,w in A]
        if not sum(len(p) for p,_ in A):return
        P=np.concatenate([p for p,_ in A]);W=np.concatenate([w for _,w in A]);ok=W[:,60:86].sum(1)-W[:,ix['AGO']]<1e-3;P,W=P[ok],W[ok]
        for m in dst:
            k=np.nonzero(near(m['P']))[0]
            if not len(k) or not len(P):continue
            d=((m['P'][k][:,None]-P[None])**2).sum(2);j=d.argmin(1);h=d[np.arange(len(k)),j]<(9e-4)**2;has=((d<(9e-4)**2)&(np.abs(m['WT'][k][:,None]-W[None]).max(2)<.03)).any(1);h&=~has;w=m['WT'][k[h]];q=W[j[h]]
            if h.any():far=max(far,np.abs(w-q).max());n+=int(h.sum());m['WT']=m['WT'].copy();m['WT'][k[h]]=q
    lentn=[m for m in keep if m['i']>=1000];own=[m for m in keep if m['i']<1000 and m['skinned']];sk=[m for m in body if not m['suit']]
    take(own,lentn);take(own+lentn,sk);print('neck points sharing the head\'s joints: %d (most differed by %.2f)'%(n,far))
def really_under(m,hid,suit):
    """of the skin triangles near cloth on every side, those with solid cloth straight above each part of them (between a bow's loops there is none)"""
    k=np.nonzero(hid)[0];o=hid.copy()
    if not len(k) or os.environ.get('UNDER')=='0':return o
    C=[]
    for q in suit:
        t=np.asarray(q['T']);C.append(q['P'][t])   # (a see-through piece's holes: kept by the lace rule)
    C=np.concatenate(C);b=np.array([(i,j,5-i-j) for i in range(6) for j in range(6-i)])/5.;T=m['T'][k];p=np.einsum('kc,tcx->tkx',b,m['P'][T]);n=np.einsum('kc,tcx->tkx',b,m['N'][T]);n/=np.linalg.norm(n,axis=2,keepdims=True)+1e-12
    lo,hi=C.min(1)-.02,C.max(1)+.02
    for x,i in enumerate(k):
        a,z=p[x].min(0),p[x].max(0);D=C[(lo<=z).all(1)&(hi>=a).all(1)]
        if not len(D):o[i]=False;continue
        e1,e2=D[:,1]-D[:,0],D[:,2]-D[:,0];h=np.cross(n[x][:,None],e2[None]);d=(e1[None]*h).sum(2);d=np.where(np.abs(d)<1e-14,np.nan,d);s_=p[x][:,None]-D[None,:,0];u=(s_*h).sum(2)/d;q=np.cross(s_,e1[None]);v=(n[x][:,None]*q).sum(2)/d;t=(e2[None]*q).sum(2)/d
        o[i]=((u>=-.01)&(v>=-.01)&(u+v<=1.01)&(t>-.006)&(t<.02)).any(1).all()
    return o
def body_of():
    nm,J,ms=sc2(CHN,0);A,R,ds=bend.doax2(S+'/%s.dxc'%C['suit']);prep(ms,ds,R);keep=[]
    if SL:rimof(None if 'CUT' in C else [m for m in ms if m['i']==C['neck']][0])
    for m in ms:
        if m['skinned']:m['P0']=m['P'];m['P']=shear(m['P']) if SL else m['P']
    if 'HANDS' in C:lent_hand,lent_neck=lent(*C['HANDS']);lent_neck=lent(*C['NECKS'])[1] if 'NECKS' in C else lent_neck;ms=ms+[lent_neck]*(C['neck']>=1000);[q.update(P0=q['P'],P=shear(q['P'])) for q in(lent_hand,lent_neck) if SL and q]
    nk=[m for m in ms if m['i']==C['neck']][0];e=nk['P'][(np.abs(nk['P'][:,0])<.06)&(nk['P'][:,2]<.055)];print('levelled neck: lowest points',np.sort(np.unique(e[:,1].round(4)))[:14])
    for m in ms:
        if not m['skinned']:continue
        m['two']=True;m['blend']=int(m['group']>0)
        if m['i'] in C['keep']:keep.append(m)
        elif m['i'] in C['part'] and m['i']!=C['hand']:
            b=dict(m);s=C['part'][m['i']](m['P']);b['T']=np.array([t for t in m['T'] if s[t].all()]);keep.append(b)
        elif m['i']==C['hand'] and 'HANDS' not in C:
            hand=clipc(m,0,WR,True,absx=True);b=dict(m);b['T']=np.array([t for t in m['T'] if (np.abs(m['P'][t,0])<.3).all()]);keep+=[hand,b] if BARE else [hand]
        elif m['i']==C['neck']:
            if 'VMAX' in C:   # the shadow of the collar she wears is painted along the picture's last rows: her neck stops at the last clean one
                _v=np.array(m['UV'],float);_k=(np.abs(m['P'][:,0])<.09)&(m['P'][:,1]<1.60)&(_v[:,1]>C['VMAX'])&(_v[:,1]<=1.0001);_v[_k,1]=C['VMAX'];m['UV']=_v.astype(np.asarray(m['UV']).dtype);print('collar shadow: %d neck points moved to clean skin'%_k.sum())
            if CHN==6:import hairline;m['tex']=hairline.paint(m['tex'])
            neck0=m;neck=clipc(m,1,NECK,True);keep.append(neck)
    if 'HANDS' in C:hand=lent_hand;keep.append(hand)
    ds=[m for m in ds if not set(m['bones'])<={1,17,21} and not set(m['bones'])<={5,11}]
    import snug;snug.split_strings([m for m in ds if m["flags"]&16],long=float(os.environ.get("LONG",".018")))
    import shrink;A['tex']=list(A['tex']);cut={}
    for m in ds:   # pieces the suit marks see-through: drawn after the solid ones, with their cut-outs
        t=m['texi'];m['blend']=0
        if m['flags']&17!=17 or m['tex'] is None or (m['tex'][...,3]<250).mean()<.001:continue
        if t not in cut:
            h,b,x=A['tex'][t]
            if h[0] not in(14,15):continue
            h,b=shrink.cutout(h,b);A['tex'][t]=(h,b,x);cut[t]=lib_dxt(b,h[1],h[2],h[0])
        m['tex']=cut[t];m['blend']=1
    if cut:print('see-through textures',sorted(cut),'on',sum(m['blend'] for m in ds),'pieces')
    for m in ds:m['S0'],m['SN']=m['P'].copy(),m['N'].copy()
    for m in ds:
        m['P']=premap(m['P'],R);P0=m['P'];m['P']=warp(P0);m['N']=fitp.normals(m,P0,m['P']);m['two']=m['suit']=bool(m['flags']&16)
    if CHN==2 and not ORIG:   # the chest's side profile follows her own costume's
        own=[m for m in ms if m['skinned'] and m['i'] in(6,11,12)];ys=np.arange(1.20,1.521,.01);prof=lambda l:np.array([sect(l,1,y,lambda q:abs(q[0])<.15)[:,2].max() for y in ys])
        a,b=prof(own),prof(ds);q=a/b;q=np.convolve(np.pad(q,2,'edge'),np.ones(5)/5,'valid');q=np.maximum(q,.88);ye=np.arange(1.10,1.641,.01);q=np.interp(ye,ys,q);q[ye>1.45]=q[np.argmin(np.abs(ye-1.45))];q=1+(q-1)*ss(ye,1.20,1.28)*(1-ss(ye,1.44,1.60));ys=ye;q=np.convolve(np.pad(q,4,'edge'),np.ones(9)/9,'valid');print('chest profile change',dict(zip(ys[::4].round(2),q[::4].round(2))))
        for m in ds:
            P=m['P'];k=np.interp(P[:,1],ys,q,1,1);w=(1-ss(np.abs(P[:,0]),.14,.20))*ss(P[:,2],.0,.05);P0=P.copy();P[:,2]*=1+(k-1)*w
    if not ORIG:   # and its front width
        ky=np.arange(1.24,1.601,.01);kx=np.interp(ky,[1.24,1.30,1.34,1.36,1.38,1.40,1.42,1.45,1.49,1.55],[1,.99,.95,.92,.885,.85,.83,.84,.91,1] if CHN==2 else [1,1,.975,.94,.90,.87,.86,.87,.93,1]);kx=np.convolve(np.pad(kx,2,'edge'),np.ones(5)/5,'valid')
        for m in ds:
            P=m['P'];x=np.abs(P[:,0]);b=(1-ss(x,.125,.215))*ss(P[:,2],-.01,.07);P=P.copy();P[:,0]*=1-(1-np.interp(P[:,1],ky,kx,1,1))*b;m['P']=P
    if ORIG and float(os.environ.get('SLIM','0')):   # the chest drawn in sideways, one even squeeze that is gone before the collarbone and the arms
        for m in ds:
            P=m['P'].copy();x=np.abs(P[:,0]);y=P[:,1];_q=[float(v) for v in os.environ.get('SLIMF','.10,.24,1.39,1.50,-.03,.07').split(',')];b=ss(y,1.18,1.33)*(1-ss(y,_q[2],_q[3]))*(1-ss(x,_q[0],_q[1]))*ss(P[:,2],_q[4],_q[5]);P[:,0]*=1-float(os.environ['SLIM'])*b;m['P']=P
    if ORIG and os.environ.get('SLIMK'):   # the squeeze height by height, to the fighter's own width: most beside the armpits, little below
        _k=np.array([[float(v) for v in a.split(':')] for a in os.environ['SLIMK'].split(',')]);_x=[float(v) for v in os.environ.get('SLIMX','.15,.245,-.03,.045').split(',')]
        _y=np.arange(1.1,1.65,.002);_f=np.interp(_y,_k[:,0],_k[:,1]);_f=np.convolve(np.pad(_f,8,'edge'),np.hanning(19)[1:-1]/np.hanning(19).sum(),'valid')
        for m in ds:P=m['P'].copy();P[:,0]*=1-(1-np.interp(P[:,1],_y,_f))*(1-ss(np.abs(P[:,0]),_x[0],_x[1]))*ss(P[:,2],_x[2],_x[3]);m['P']=P
    import sho
    for m in ds if not ORIG else []:m['P']=sho.shape(m['P'],None,js,*((.012,.195,.05) if CHN==2 else (.010,.172,.035)))
    skin=[m for m in ds if not m['suit']];near=lambda q:abs(q[0])<.075
    if CHN==1:   # her neck stands 37 mm behind the body's: levelled by the slant where each point will be once it leans there, or levelling and back leave a hump
        _q=[m['P'].copy() for m in ds];_dz=-.037;_ln=lambda P:ss(P[:,1],1.28,NECK-.006)*(1-ss(np.abs(P[:,0]),.07,.22));_za=sect([neck0],1,NECK+.002,near)[:,2]
        for _ in range(6):
            for m,p in zip(ds,_q):
                l=p.copy()
                for _i in range(8):l=p.copy();l[:,2]+=_dz*_ln(m['P'] if _i else p);l=shear(l);m['P']=np.stack([p[:,0],l[:,1],p[:,2]],1)
            _zb=sect(skin,1,NECK-.004,near)[:,2];_d=(_za.min()+_za.max()-_zb.min()-_zb.max())/2;print('neck stands off %.1f mm, levelled for %.1f'%(1e3*_d,1e3*_dz))
            if abs(_d-_dz)<.0005:break
            _dz=_d
    else:
        for m in ds:m['P']=shear(m['P']) if SL else m['P']
    a=sect([neck0],1,NECK+.002,near);b=sect(skin,1,NECK-.004,near);ca=(a[:,[0,2]].min(0)+a[:,[0,2]].max(0))/2;cb=(b[:,[0,2]].min(0)+b[:,[0,2]].max(0))/2;fa,fb=radial(a,ca,[0,2]),radial(b,cb,[0,2])
    an=np.linspace(-3,3,40);print('neck: centre off %.1f mm, radius %.1f vs %.1f'%(1e3*np.hypot(*(ca-cb)),1e3*fa(an).mean(),1e3*fb(an).mean()));W=[]
    for s in(1,-1):
        q=sect(skin,0,s*(WR-.004),lambda q:q[1]>1.3);c2=(q[:,1:].min(0)+q[:,1:].max(0))/2;f2=radial(q,c2,[1,2])
        if C['hand'] is not None:p=sect([hand],0,s*(WR+.004),lambda q:True);c1=(p[:,1:].min(0)+p[:,1:].max(0))/2;W.append((s,c1,c2,radial(p,c1,[1,2]),f2,WR-(.09 if BARE else .19),WR-.006))
        else:   # the arm goes inside the bracer
            g=[m for m in ms if m['i']==17];p=sect(g,0,s*.52,lambda q:True);c1=(p[:,1:].min(0)+p[:,1:].max(0))/2;f1=radial(p,c1,[1,2]);W.append((s,c1,c2,lambda a,f1=f1:f1(a)*.97,f2,.475,.515))
    for m in ds:
        P=m['P'];w=ss(P[:,1],NECK-.065,NECK-.006)*(np.abs(P[:,0])<.09);q=P[:,[0,2]]-cb;an=np.arctan2(q[:,1],q[:,0]);t=ca+q*(fa(an)/fb(an))[:,None]
        if ORIG:   # the whole chest leans the few mm to the fighter's neck, gently; only the last 2.5 cm take its outline
            lean=ss(P[:,1],1.28,NECK-.006)*(1-ss(np.abs(P[:,0]),.07,.22));w=ss(P[:,1],NECK-.025,NECK-.004)*(1-ss(np.abs(P[:,0]),.07,.10));P[:,[0,2]]+=(ca-cb)*lean[:,None]*(1-w[:,None])+(t-P[:,[0,2]])*w[:,None]
        else:P[:,[0,2]]+=(t-P[:,[0,2]])*w[:,None]
        for s,c1,c2,f1,f2,l,h in W:
            w=ss(s*P[:,0],l,h);q=P[:,1:]-c2;an=np.arctan2(q[:,1],q[:,0]);t=c1+q*(f1(an)/f2(an))[:,None];P[:,1:]+=(t-P[:,1:])*w[:,None]
    if ORIG and float(os.environ.get('OWN','0')) and CHN not in(1,6,8):own_shape(ms,ds,skin,float(os.environ['OWN']),float(os.environ.get('RIB','.5')))   # (not after Mina's jacket, Ivy's corset or Xianghua's dress: they made cones of the chest, or flattened it)
    finalp.weld(skin)
    def tone(l,sel):
        c=[]
        for m in l:
            k=sel(m['P'])
            if k.any():h,w=m['tex'].shape[:2];uv=m['UV'][k];c.append(m['tex'][(uv[:,1]*h).astype(int)%h,(uv[:,0]*w).astype(int)%w,:3])
        return np.median(np.concatenate(c),0)
    lo,hi=C['tone'];fr=lambda lo,hi:(lambda P:(P[:,1]>lo)&(P[:,1]<hi)&(np.abs(P[:,0])<.06)&(P[:,2]>-.02))
    ta,tb=tone([neck0],fr(lo,hi)),tone(skin,fr(NECK-.05,NECK))
    if 'SKIN' in C:   # her own shoulders against the new ones (her neck is painted in the chin's shadow)
        sh_=lambda P:(np.abs(P[:,0])>.13)&(np.abs(P[:,0])<.36)&(P[:,1]>1.40)&(P[:,2]>-.03);ts=tone([m for m in sc2(CHN,C['SKIN'][0])[2] if m['i']==C['SKIN'][1]],sh_);ta,tb=(ta/ta.mean()+ts/ts.mean())/2*ts.mean(),tone(skin,sh_)
    tint=ta/tb;hr=np.ones(3);print('tint',tint.round(3))
    if C['hand'] is not None:
        th=tone([hand],lambda P:np.abs(P[:,0])<WR+.035);tr=tone(skin,lambda P:(np.abs(P[:,0])>WR-.05)&(np.abs(P[:,0])<WR));hr=th/(tr*tint);print('hand against arm tone',hr.round(3))
    if CHN==2:   # her own bracers stay: no cuffs or wristbands past them
        for m in ds:
            if m['suit']:m['T']=m['T'][~(np.abs(m['P'][m['T'],0])>WR-.02).any(1)]
        ds=[m for m in ds if len(m['T'])]
    global SRC;SRC=[dict(S0=m['S0'],SN=m['SN'],T=m['T'],P=m['P'].copy(),suit=m['suit']) for m in ds]
    body=[]
    un=[[],[]];cu=[]
    for m in ds:
        if m['suit']:body.append(m);continue
        m['tint']=tuple(tint);u=neckclip(m,NECK);k=neckclip(m,NECK-GAP)
        if (np.abs(m['P'][:,0])>(.5 if BARE else .35)).any():
            u=clip(u,0,WR,False,absx=True);k=clip(k,0,WR-(GAP if C['hand'] is not None else 0),False,absx=True)
        un[0].append(u);cu.append(k)
    body+=cu
    return ms,keep,body,cu,un[0],neck,(hand if C['hand'] is not None else None),tint,hr,A
def samp(m,uv):
    h,w=m['tex'].shape[:2];return np.mean([m['tex'][((uv[:,1]*h).astype(int)+dy)%h,((uv[:,0]*w).astype(int)+dx)%w,:3] for dx in(-4,-2,0,2,4) for dy in(-4,-2,0,2,4)],0).astype(float)
HEAD=1.10
def sampx(m,uv):
    h,w=m['tex'].shape[:2];x=uv[:,0]*w-.5;y=uv[:,1]*h-.5;i=np.floor(x).astype(int);j=np.floor(y).astype(int);a=(x-i)[:,None];b=(y-j)[:,None];t=m['tex'][:,:,:3].astype(float);g=lambda j,i:t[j%h,i%w]
    return (g(j,i)*(1-a)+g(j,i+1)*a)*(1-b)+(g(j+1,i)*(1-a)+g(j+1,i+1)*a)*b
def tonefix(skin,host,tint,ax,at,sel,r,lim):
    """body colour = the host's own colour along the rim, fading out over r"""
    f=lambda P:np.abs((np.abs(P[:,0]) if ax==0 else P[:,ax])-at)<1e-5
    k=f(host['P']);hp,hc=host['P'][k],sampx(host,host['UV'][k]);rp=[];rr=[]
    for m in skin:
        k=np.nonzero(f(m['P'])&lim(m['P']))[0]
        if len(k):
            d=((m['P'][k,None]-hp[None])**2).sum(2);j=d.argmin(1);ok=d.min(1)<1e-6;rp.append(m['P'][k][ok]);rr.append((hc[j]/(sampx(m,m['UV'][k])*tint))[ok])
    rp,rr=np.concatenate(rp),np.clip(np.concatenate(rr),.75,1.3);print('  tone at the rim: host/body min %s max %s'%(rr.min(0).round(2),rr.max(0).round(2)))
    for m in skin:
        w=1-ss(sel(m['P']),0,r);k=np.nonzero((w>0)&lim(m['P']))[0]
        if len(k):
            d=((m['P'][k,None]-rp[None])**2).sum(2);g=np.exp(-(d-d.min(1,keepdims=True))/(2*(.004+.25*(1-w[k,None])*r)**2));g/=g.sum(1,keepdims=True);m['vc'][k]*=1+(g@rr-1)*w[k,None]
def unwrap(skin):
    """a triangle at a join whose corners lie a whole picture apart (the picture repeats) gets corners of its own beside each other"""
    for m in skin:
        T=np.array(m['T']).reshape(-1,3);U=np.asarray(m['UV'],float);n=len(m['P'])
        if not len(T):continue
        u=U[T];s=np.round(u[:,:1]-u);v=u+s;bad=np.nonzero((np.ptp(u,1).max(1)>.5)&(np.ptp(v,1).max(1)<np.ptp(u,1).max(1)-.3))[0]
        new={}
        for t in bad:
            for c in range(3):
                if s[t,c].any():T[t,c]=new.setdefault((T[t,c],)+tuple(s[t,c]),n+len(new))
        if not new:continue
        src=[k[0] for k in new]
        for k,a in list(m.items()):
            if k not in('T','tex') and isinstance(a,np.ndarray) and a.ndim and len(a)==n:m[k]=np.concatenate([a,a[src]])
        m['UV'][n:]+=np.array([k[1:] for k in new]);m['T']=T
        if 'fix' in m:m['fix'].update({n+i:m['fix'][a] for i,a in enumerate(src) if a in m['fix']})
        print('unwrapped',len(bad),'triangles at a join')
def seal(skin,tol=.001):
    """edge points of neighbouring pieces that nearly meet become one point; points lying on a neighbour's edge split it"""
    P=np.concatenate([m['P'] for m in skin]);n=len(P);off=np.cumsum([0]+[len(m['P']) for m in skin]);T=np.concatenate([m['T']+o for m,o in zip(skin,off)])
    _,iv=np.unique(np.round(P,6),axis=0,return_inverse=True);iv=iv.ravel();E={}
    for t in T:
        for a,b in((0,1),(1,2),(2,0)):
            if iv[t[a]]!=iv[t[b]]:E.setdefault(tuple(sorted((iv[t[a]],iv[t[b]]))),[]).append((t[a],t[b]))
    ov=np.unique([x for e in E.values() if len(e)==1 for x in e[0]]);par=np.arange(n)
    def find(x):
        while par[x]!=x:x=par[x]
        return x
    first={}
    for i in range(n):
        j=first.setdefault(iv[i],i);par[find(i)]=find(j)
    for c in range(0,len(ov),300):
        d=((P[ov[c:c+300],None]-P[ov][None])**2).sum(2)
        for a,b in np.argwhere(d<tol**2):par[find(ov[c+a])]=find(ov[b])
    fx={off[i]+v:x for i,m in enumerate(skin) for v,x in m.get('fix',{}).items()};g={}
    for i in range(n):g.setdefault(find(i),[]).append(i)
    W=np.concatenate([m['WT'] for m in skin]);N=np.concatenate([m['N'] for m in skin]);V=np.concatenate([m['vc'] for m in skin]);mx=0;nc=0
    for l in g.values():
        if len(l)<2:continue
        h=[i for i in l if i in fx];mx=max(mx,np.ptp(P[l],0).max());nc+=np.ptp(P[l],0).max()>1e-6;P[l]=P[h[0]] if h else P[l].mean(0)
        if h:W[l]=W[h[0]]
        else:q=W[l].mean(0);q=np.maximum(q-max(np.sort(q)[-4],.035),0);W[l]=q/q.sum()
        q=N[l]/(np.linalg.norm(N[l],axis=1,keepdims=True)+1e-12);a=q.mean(0)
        if (q@a>.3*np.linalg.norm(a)).all():N[l]=a/np.linalg.norm(a)
        V[l]=V[h[0]] if h else V[l]
    for i,m in enumerate(skin):
        for f,A in(('P',P),('WT',W),('N',N),('vc',V)):m[f]=A[off[i]:off[i+1]].copy()
        t=m['T'];p=m['P'];m['T']=t[(np.linalg.norm(np.cross(p[t[:,1]]-p[t[:,0]],p[t[:,2]]-p[t[:,0]]),axis=1)>1e-12)]
    print('sealed: joined',nc,'groups, widest %.2f mm'%(1e3*mx));split=0
    for it in range(6):
        E={};key=lambda p:tuple(np.round(p,6))
        for i,m in enumerate(skin):
            for ti,t in enumerate(m['T']):
                for a in range(3):
                    x,y=key(m['P'][t[a]]),key(m['P'][t[(a+1)%3]])
                    if x!=y:E.setdefault((min(x,y),max(x,y)),[]).append((i,ti,a))
        op=[(k,v[0]) for k,v in E.items() if len(v)==1];A=np.array([k[0] for k,_ in op]);B=np.array([k[1] for k,_ in op]);src={}
        for k,(i,ti,a) in op:
            t=skin[i]['T'][ti];src[key(skin[i]['P'][t[a]])]=(i,t[a]);src[key(skin[i]['P'][t[(a+1)%3]])]=(i,t[(a+1)%3])
        done=set();c=0
        for p,(si,sv) in src.items():
            q=np.array(p);ab=B-A;s=((q-A)*ab).sum(1)/((ab**2).sum(1)+1e-15);d=np.linalg.norm(A+ab*s[:,None]-q,axis=1);L=np.linalg.norm(ab,axis=1);d[(s*L<.0008)|((1-s)*L<.0008)]=9;j=d.argmin()
            if d[j]>.0015:continue
            i,ti,a=op[j][1]
            if (i,ti) in done:continue
            m=skin[i];t=m['T'][ti].copy();u,v,w=t[a],t[(a+1)%3],t[(a+2)%3];f=np.linalg.norm(q-m['P'][u])/L[j]
            if (i,int(u))==(si,int(sv)) or (i,int(w))==(si,int(sv)):continue
            z=len(m['P']);x=skin[si]
            for k,val in(('P',x['P'][sv]),('N',x['N'][sv]),('WT',x['WT'][sv]),('vc',x['vc'][sv]),('UV',m['UV'][u]*(1-f)+m['UV'][v]*f)):m[k]=np.r_[m[k],np.asarray(val)[None]]
            m['T'][ti]=(u,z,w);m['T']=np.r_[m['T'],[(z,v,w)]];done.add((i,ti));c+=1
        split+=c
        if not c:break
    print('  edges split',split)
def _smooth(body,js,G):
    import sho
    for m in body if not XW else []:m['WT']=sho.weights(m['P'],m['WT'],js,G,*((.11,.30) if CHN==2 else (.095,.265)),1.40,1.49,0)
    if ORIG:   # joint weights as smooth as the shape: the fighter's own mesh is coarse, and its steps showed as creases
        Q=np.concatenate([m['P'] for m in body]);w0_=np.concatenate([m['WT'] for m in body]);_,f_,iv=np.unique(np.round(Q,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();g=[];at=0
        for m in body:g.append(iv[np.asarray(m['T'])+at]);at+=len(m['P'])
        g=np.concatenate(g);E=np.concatenate([g[:,[0,1]],g[:,[1,2]],g[:,[2,0]]]);E=np.unique(np.sort(E[E[:,0]!=E[:,1]],1),axis=0);X=w0_[f_];p=Q[f_];L=1/(np.linalg.norm(p[E[:,0]]-p[E[:,1]],axis=1)+.002);on=ss(p[:,1],1.12,1.24)*(1-ss(np.abs(p[:,0]),.30,.38))
        if XW:on=ss(p[:,1],1.27,1.32)*ss(np.abs(p[:,0]),.055,.08)*(1-ss(np.abs(p[:,0]),.30,.36))   # XBV's weights only need their steps taken off for the wider swings
        c=np.bincount(E[:,0],L,len(p))+np.bincount(E[:,1],L,len(p));k=np.nonzero((on>0)&(c>0))[0]
        for _ in range(int(os.environ.get('WSM','12' if XW else '40'))):
            A_=np.zeros_like(X);np.add.at(A_,E[:,0],X[E[:,1]]*L[:,None]);np.add.at(A_,E[:,1],X[E[:,0]]*L[:,None]);X[k]+=.6*on[k,None]*(A_[k]/c[k,None]-X[k])
        at=0
        for m in body:m['WT']=X[iv[at:at+len(m['P'])]].copy();at+=len(m['P'])
def main():
    ms,keep,body,skin,uncut,neck,hand,tint,hr,A=body_of();G,_,_=solve(ms);sk=[m for m in ms if m['skinned']]
    M=np.zeros((NJ,NJ))
    for i,j in enumerate(js):M[i,i if j['name'].startswith(CHESTJ) else MAIN[i] if j['type'] in(11,12,3) else i]=1
    BAD=[i for i,j in enumerate(js) if j['name'].startswith(('SK','SODE','ASI_h','MAEG','KAMI','USIRO','MUNEK','PONI','ERI','ASIKUBIL'))]
    # not the points nothing carries (the copy cut for her hands: its feet went to the chest joint), nor shoe ribbons
    P=np.concatenate([m['P'] for m in sk]);W=np.concatenate([m['WT'] for m in sk]);ok=(W[:,BAD].sum(1)<1e-6)&(P[:,1]<NECK+.03);SWING=[i for i,j in enumerate(js) if j['type'] in(11,12) and not j['name'].startswith(CHESTJ)];ok&=(W.sum(1)>.5)&~((W[:,SWING].sum(1)>1e-6)&(P[:,1]<.5));P,W=P[ok],W[ok]@M
    TT=sorted([i for i,j in enumerate(js) if j['name'].startswith(CHESTJ)],key=lambda i:js[i]['name']);s0=W[:,TT];W=W.copy();W[:,TT]=0;z=W.sum(1)<1e-4;W[z,ix['MUNE2']]=1;W/=W.sum(1,keepdims=True)
    ct=P[:,2]>-.02;print('chest joints',[(js[t]['name'],'most weight %.2f'%s0[:,k].max(),'centre',(P*s0[:,[k]]).sum(0)/s0[:,k].sum()) for k,t in enumerate(TT)])
    def chest(p):
        d=((p[:,None]-P[ct][None])**2).sum(2);g=np.exp(-d/(2*.022**2))+1e-30;f=g@s0[ct]/g.sum(1)[:,None];near=ss(-np.sqrt(d.min(1)),-.07,-.035);return CHEST*f*near[:,None]*ss(p[:,2],.0,.04)[:,None]
    for m in body:
        uq,inv=np.unique(np.round(m['P'],4),axis=0,return_inverse=True);inv=inv.ravel()
        d=((uq[:,None]-P[None])**2).sum(2);k=np.argpartition(d,8,axis=1)[:,:8];dd=np.take_along_axis(d,k,1);w=1/(dd+.004**2)**1.5;w/=w.sum(1,keepdims=True)
        N=np.einsum('vk,vkj->vj',w,W[k])[inv];y=m['P'][:,1];lo=(.24,.34) if BARE else (.20,.30);h=(ss(y,*lo)*(1-ss(y,1.12,1.30)))[:,None];X=m['WT']*h+N*(1-h)
        if XW:   # XBV's own weights from the ribs up and out along the arms, handing over to the fighter's only at the neck
            p_=m['P'];r_=ss(p_[:,1],1.20,1.32)*(1-ss(p_[:,1],1.49,1.545)*(1-ss(np.abs(p_[:,0]),.065,.11)));X=X*(1-r_[:,None])+m['WT']*r_[:,None]
        c=chest(uq)[inv];X*=1-c.sum(1,keepdims=True);X[:,TT]+=c;m['WT']=X
    if ORIG:_smooth(body,js,G)
    # near the cuts: the host rim's own weights
    for host,ax,at,sel,r in([(neck,1,NECK,lambda p:np.where(np.abs(p[:,0])<.09,NECK-p[:,1],9),.05)]+([(hand,0,WR,lambda p:WR-np.abs(p[:,0]),.09)] if hand is not None else [])):
        on=np.abs((np.abs(host['P'][:,ax]) if ax==0 else host['P'][:,ax])-at)<1e-6;rp,rw,rn,rc=(host[f][on] for f in('P','WT','N','col'));rn=rn.copy()
        if ax==1:rn[:,1]=np.maximum(rn[:,1],-.15);z=np.linalg.norm(rn,axis=1,keepdims=True);rn/=z
        for m in body:
            w=1-ss(sel(m['P']),0,r);k=np.nonzero(w>0)[0]
            if len(k):
                d=((m['P'][k,None]-rp[None])**2).sum(2);g=np.exp(-(d-d.min(1,keepdims=True))/(2*.005**2));g/=g.sum(1,keepdims=True);m['WT'][k]=m['WT'][k]*(1-w[k,None])+(g@rw)*w[k,None]
                if not m['suit']:
                    gn=np.exp(-(d-d.min(1,keepdims=True))/(2*.014**2));n=gn@rn/gn.sum(1,keepdims=True);w2=1-ss(sel(m['P'][k]),0,r*.8);m['N'][k]=m['N'][k]*(1-w2[:,None])+n*w2[:,None];vc=m.setdefault('vc',np.ones((len(m['P']),3)));t=(g@rc[:,:3])*np.minimum(hr,1)**(ax==0);vc[k]*=1-(1-t)*w2[:,None]
    for host,ax,at in [(neck,1,NECK)]+([(hand,0,WR)] if hand is not None else []):
        on=np.nonzero(np.abs((np.abs(host['P'][:,0]) if ax==0 else host['P'][:,1])-at)<1e-6)[0]
        for f in('P','N','WT','col'):host[f]=np.array(host[f],float)
        g={}
        for i in on:
            for k,l in g.items():
                if np.abs(host['P'][i]-host['P'][l[0]]).max()<3e-5:l.append(i);break
            else:g[i]=[i]
        for l in g.values():
            for f in('P','N','WT','col'):host[f][l]=host[f][l].mean(0)
        print('host rim',len(on),'vertices at',len(g),'places')
    print('neck');zipper(skin,uncut,[neck],1,NECK,1,lambda p:abs(p[0])<.1)
    if hand is not None:
        for s in(1,-1):print('wrist',s);zipper(skin,uncut,[hand],0,s*WR,s,lambda p:p[1]>1.3)
    for m in skin:   # colours: rim vertices added by the zipper
        vc=m.get('vc',np.ones((0,3)));q=np.ones((len(m['P']),3));q[:len(vc)]=vc
        for v,(w,n,c) in m.get('fix',{}).items():q[v]=c[:3]*(np.minimum(hr,1) if abs(m['P'][v][0])>.35 else 1)
        m['vc']=q
    # coincident vertices: one set of weights, at most three joints; then the rims exactly the host's
    Q=np.concatenate([m['P'] for m in body]);Aw=np.concatenate([m['WT'] for m in body]);_,inv=np.unique(np.round(Q/.0004).astype(int),axis=0,return_inverse=True);inv=inv.ravel()
    B=np.zeros((inv.max()+1,NJ));np.add.at(B,inv,Aw);B/=B.sum(1,keepdims=True);B=np.maximum(B-np.maximum(np.sort(B,1)[:,[-4]],.035),0);B/=B.sum(1,keepdims=True);Aw=B[inv];at=0
    for m in body:
        m['WT']=Aw[at:at+len(m['P'])].copy();at+=len(m['P'])
        for v,(w,n,c) in m.get('fix',{}).items():
            if abs(m['P'][v][0])<.3 and n[1]<-.3:n=np.array([n[0],-.15,max(n[2],.05)]);n=n/np.linalg.norm(n)
            m['WT'][v]=w;m['N'][v]=n
    import sho
    for m in skin if not ORIG else []:
        q=sho.weights(m['P'],m['WT'],js,G,*((.11,.30) if CHN==2 else (.095,.265)),1.40,1.49,0);ch_=np.abs(q-m['WT']).max(1)>1e-9;q=np.maximum(q-np.maximum(np.sort(q,1)[:,[-4]],.02),0);q/=q.sum(1,keepdims=True);m['WT'][ch_]=q[ch_]
    if CHN not in(2,5):
        for m in body:m['WT']=sho.elbow(m['P'],m['WT'],js,joint_rest(CHN)['UDE_L'][0])
    for m in skin:m['vc']=m['vc']/HEAD
    tonefix(skin,neck,tint*HEAD/HEAD,1,NECK,lambda p:NECK-p[:,1],.07,lambda p:np.abs(p[:,0])<.09)
    if hand is not None:tonefix(skin,hand,tint*np.minimum(hr,1),0,WR,lambda p:WR-np.abs(p[:,0]),.09,lambda p:np.abs(p[:,0])>(.4 if BARE else .28))
    DIM=float(os.environ.get('DIM','.84' if CHN==2 else '.90'))   # down to the fighter's own skin brightness, exact at the joins
    for m in skin:
        P=m['P'];a=1-ss(NECK-P[:,1],0,.08);a=a*(np.abs(P[:,0])<.12);b=(1-ss(WR-np.abs(P[:,0]),0,.12))*(P[:,1]>1.3);m['vc']=m['vc']*(DIM+(1-DIM)*np.maximum(a,b))[:,None]
    seal(skin);sho.patch(skin,neck,lambda p:abs(p[0])<.08 and p[1]>1.49);mk_=[np.zeros(len(m['P'])) for m in skin]
    if not ORIG:
        mk_=sho.relax(skin,CHN);sho.pit(skin,js,ix,amt=float(os.environ.get('PIT','.5')));(int(os.environ.get('ROUND','8')) and sho.relax(skin,CHN,pit=True,outer=2,inner=int(os.environ.get('ROUND','8')),mu=.42,wit=int(os.environ.get('WIT','4'))));mk_=[np.maximum(a,b) for a,b in zip(mk_,sho.relax(skin,CHN,elbow=True,outer=2,inner=8,mu=.47,wit=8))] if CHN==5 else mk_
    if CHN!=2 and int(os.environ.get('ELB','1')):   # the elbow turns over more of the arm, and is round while bent
        mk_=sho.relax(skin,CHN,elbow=True,outer=2,inner=int(os.environ.get('EIN','10')),mu=float(os.environ.get('EMU','.44')),wit=int(os.environ.get('EWI','14')),xe=joint_rest(CHN)['UDE_L'][0],lo=20)
    oldN=[m['N'].copy() for m in skin];finalp.weld(skin)
    for m,o,k in zip(skin,oldN,mk_):
        q=m['N'];q=q*np.sign((q*o).sum(1,keepdims=True)+1e-12);m['N']=o*(1-k[:,None])+q*k[:,None];m['N']/=np.linalg.norm(m['N'],axis=1,keepdims=True)+1e-12
    unwrap(skin) if CHN not in(2,5) else 0
    tint=tint*HEAD;import bake;bake.bake(skin,[neck]+([hand] if hand is not None else []),tint,A);tint=np.ones(3);[m.update(tint=(1.,1.,1.)) for m in skin]
    # the suit follows the skin under it, and covered skin sits 3 mm lower so it can't come through
    suit=[m for m in body if m['suit']];SP=np.concatenate([m['P'] for m in skin]);SW=np.concatenate([m['WT'] for m in skin])
    def cap(B):
        B=np.maximum(B-np.maximum(np.sort(B,1)[:,[-4]],.035),0);return B/B.sum(1,keepdims=True)
    import snug
    if os.environ.get('FINE','1')=='1':
        _in=lambda p:(p[:,1]>1.39)&(p[:,1]<1.60)&(np.abs(p[:,0])<.21)
        _cl=lambda p:ss(p[:,1],1.38,1.42)*(1-ss(p[:,1],1.545,1.57))*(1-ss(np.abs(p[:,0]),.17,.22));(ORIG or snug.calm(skin,_cl))
        # and under the cloth, flat: a skin triangle larger than a band is never wholly covered, so it was kept and came through as she bends
        _cp=np.concatenate([np.concatenate([q['P'],q['P'][q['T']].mean(1)]) for q in suit]);_cp=_cp[np.unique(np.round(_cp/.006).astype(int),axis=0,return_index=True)[1]].astype('f4')
        _un=lambda p:(p[:,1]<1.39)&(p[:,1]>.7)&(__import__('quick').dist(p.astype('f4'),_cp,.0161)<.016)
        snug.refine(skin,_un,cap,long=.018,curve=0.,most=1500)
        if not ORIG:
            snug.refine(skin,_in,cap,long=float(os.environ.get('FLONG','.014')),curve=.5,fade=lambda p:float(_cl(p[None])[0]));snug.calm(skin,lambda p:ss(p[:,1],1.40,1.44)*(1-ss(p[:,1],1.545,1.57))*(1-ss(np.abs(p[:,0]),.16,.20)))
    so=[q for q in SRC if q['suit']];sb=[q for q in SRC if not q['suit']];V0,N0,V1,TT0=snug.join(sb,'S0','SN','P')
    # cloth that comes to lie beside what it covers (283's narrow cups sat too high on Taki; 156's braces run down the outer side in their own game)
    _sl={'leifang_283':(.057,.329,.135,-.021,-.022,.045),'leifang_156':(.058,.329,.135,-.015,0,.06),'helena_156':(.0625,.3385,.129,-.015,0,.06)}.get(os.path.basename(os.environ['SUIT']))
    if _sl:
        _x,_y,_z,_dx,_dy,_sg=_sl;_dx=float(os.environ.get('SLIDEX',_dx));snug.slide(so,V0,N0,TT0,[(_x,_y,_z),(-_x,_y,_z)],(_dx,_dy,0),_sg)
        for m,q in zip(suit,so):
            if len(m.get('S0',()))==len(q['S0']):m['S0']=q['S0'].copy()
    snug.lay(suit,np.concatenate([q['S0'] for q in so]),(V0,N0,TT0),V1,(lambda p,n,w,t:(p,n,t,w))(*snug.join(skin+[neck],'P','N','WT')),cap)
    _ps=sho.poses(CHN,24);
    if os.environ.get('RIG'):import pickle;pickle.dump(dict(suit=suit,skin=skin+[neck],ps=_ps,src=([q['S0'] for q in so],V0,N0,TT0),keep=keep),open(os.environ['RIG'],'wb'));raise SystemExit
    _pt=__import__('parted').look if os.environ.get('PARTS') else __import__('hip').look if os.environ.get('HIP') else (lambda *a:0);_pt(suit,'laid')
    snug.skirt(suit,skin,_ps,posed,cap);_pt(suit,'skirt')
    if os.environ.get('PLAIN')!='1':
        _sr=([q['S0'] for q in so],V0,N0,TT0);snug.taut(suit,skin+[neck],_ps,src=_sr);_bd=snug.ribbon(suit,skin+[neck],_ps,_sr);snug.pose_lift(suit,skin+[neck],_ps[:18],posed,most=float(os.environ.get('LIFT','.001')),band=_bd);
        _lv=list({id(m):m for m in suit+skin+[neck]}.values())   # pressed on with the neck at its real slant, which is how the game poses it
        if SL:_was=[m['P'].copy() for m in _lv];_un=[unshear(m['P']) for m in _lv];[m.update(P=p) for m,p in zip(_lv,_un)]
        snug.hug(suit,skin+[neck],_ps,cap,cloth=float(os.environ.get('HCL','0')),laid=np.concatenate(_sr[0]))
        if SL:
            for m,w,u in zip(_lv,_was,_un):m['P']=w if m['P'] is u else shear(m['P'])
            print('slant there and back: %.2f mm at most'%(1e3*max(np.abs(unshear(shear(u))-u).max() for u in _un)))
    import bow;bow.tie(suit,skin+[neck]);_pt(suit,'bow')
    import lift;lift.out(suit,skin+[neck]);_pt(suit,'lift')
    import fringe;fringe.hang(suit);import seamw;seamw.join(suit)
    if os.environ.get('CKPT'):import pickle;pickle.dump((suit,[q['S0'] for q in so],skin+[neck],keep),open(os.environ['CKPT'],'wb'));raise SystemExit
    import weld;weld.close(suit);weld.hems(suit);weld.bridge(suit,skin+[neck]);_pt(suit,'weld')
    import cord;_cord=cord.make(suit,[q['S0'] for q in so],skin+[neck]) if ORIG and os.environ.get('LIVE','1')=='1' else []
    import tight;_tied=_cord or tight.halter(suit,[q['S0'] for q in so],skin+[neck],_ps) if ORIG and os.environ.get('TIGHT','0')=='1' and not os.environ['SUIT'].endswith(('helena_177','leifang_110','leifang_255','leifang_87','leifang_46')) else []
    _pt(suit,'cord/tight')
    if ORIG and not _tied and os.environ.get('DRAW','1')=='1' and not os.environ['SUIT'].endswith(('leifang_46',)+tuple('helena_%d'%n for n in range(273,283))):snug.draw_in(suit,skin+[neck],cap,frames=_ps[:8],posed=posed)
    if ORIG and os.environ.get('LIVE','1')=='1':fringe.swing(suit);import skirt;skirt.swing(suit,skin,[(np.array(joint_rest(CHN)['MOMO_'+s]),np.array(joint_rest(CHN)['HIZA_'+s]),ix['MOMO_'+s]) for s in 'LR'])
    _pt(suit,'draw_in');weld.sink(suit,skin+[neck]);_pt(suit,'end')
    weld.straight(suit);weld.spine(suit,skin);import bowtie;bowtie.stiff(suit);weld.strip(suit)   # (last: closing the seams would mix the band into it)
    _sl=[m['S0'] if len(m.get('S0',()))==len(m['P']) else q['S0'] for m,q in zip(suit,so)];os.environ.get('CMP') and print('layers before/after the fix',[sum(int(d.sum()) for d in snug.layers(l,suit)) if all(len(p)>np.asarray(m['T']).max(initial=0) for p,m in zip(l,suit)) else 'stale' for l in([q['S0'] for q in so],_sl)],len(suit),len(so));drop=snug.layers(_sl,suit);drop=[d&~np.isin(m['T'],m['cord']).any(1) if 'cord' in m else d for m,d in zip(suit,drop)];print('inner cloth hidden by an outer layer: triangles dropped',sum(int(d.sum()) for d in drop))
    if os.environ.get('LAYERS','1')=='0':drop=[d&False for d in drop]
    if os.environ.get('OVER','1')=='1' and all(len(p)==len(m['P']) for p,m in zip(_sl,suit)):snug.over(_sl,suit)
    for m,d in zip(suit,drop):m['T']=m['T'][~d]
    suit=[m for m in suit if len(m['T'])]
    for m in skin:m['PF'],m['TF']=m['P'].copy(),m['T'].copy()   # the whole skin, before what is covered is lowered and dropped: strap gaps are measured to it
    # the see-through pass hides nothing behind it (a braid at the back came through the front): cloth without holes goes with the solid pieces
    fine=np.array([(a,b,14-a-b) for a in range(15) for b in range(15-a)])/14.
    for m in [m for m in suit if m.get('blend')]:
        uv=np.einsum('kc,tcx->tkx',fine,m['UV'][m['T']]);h_,w_=m['tex'].shape[:2];full=(m['tex'][np.floor(uv[...,1]*h_).astype(int)%h_,np.floor(uv[...,0]*w_).astype(int)%w_,3]>=250).all(1)
        print('see-through piece: %d of %d triangles have holes'%((~full).sum(),len(full)))
        if full.any():d=dict(m);d['blend']=0;d['T']=m['T'][full];m['T']=m['T'][~full];suit.append(d);body.append(d)
    suit=[m for m in suit if len(m['T'])]
    bary=np.array([(a,b,6-a-b) for a in range(7) for b in range(7-a)])/6.
    cov=[];open_=[];lace=[]
    for m in suit:   # only solid cloth covers: skin shows through the holes of a see-through piece
        p=np.einsum('kc,tcx->tkx',bary,m['P'][m['T']]).reshape(-1,3)
        if m.get('blend'):
            uv=np.einsum('kc,tcx->tkx',bary,m['UV'][m['T']]).reshape(-1,2);h_,w_=m['tex'].shape[:2];k=m['tex'][np.floor(uv[:,1]*h_).astype(int)%h_,np.floor(uv[:,0]*w_).astype(int)%w_,3]>=250;open_.append(p[~k]);lace.append(p);p=p[k]
        cov.append(p)
    cov=np.concatenate(cov);SP0=np.concatenate([m['P'] for m in suit]);T0=[];at=0
    for m in suit:T0.append(m['T']+at);at+=len(m['P'])
    T0=np.concatenate(T0);_,iv=np.unique(np.round(SP0,4),axis=0,return_inverse=True);iv=iv.ravel();E={}
    for t in T0:
        for a,b in((0,1),(1,2),(2,0)):k=tuple(sorted((iv[t[a]],iv[t[b]])));E.setdefault(k,[]).append((t[a],t[b]))
    rim=np.concatenate([SP0[e[0][0]]+(SP0[e[0][1]]-SP0[e[0][0]])*np.linspace(0,1,6)[:,None] for k,e in E.items() if len(e)==1 and k[0]!=k[1]]);rim=np.concatenate([rim]+open_);np_=nh_=0;TUCK=float(os.environ.get('TUCK','.0015'))
    import quick;dist=lambda A,B:quick.dist(A,B,.0145)
    for m in skin:
        box=np.where((m['P'][:,1]>SP0[:,1].min()-.01)&(m['P'][:,1]<SP0[:,1].max()+.01)&(np.abs(m['P'][:,0])<np.abs(SP0[:,0]).max()+.01))[0]
        if not len(box):continue
        uq,inv=np.unique(np.round(m['P'][box],4),axis=0,return_inverse=True);inv=inv.ravel();w=(dist(uq,cov.astype('f4'))<.009)*ss(dist(uq,rim),.006,.014);w=w[inv]*(1-ss(m['P'][box][:,1],1.47,1.50));m['P'][box]-=m['N'][box]/np.linalg.norm(m['N'][box],axis=1,keepdims=True)*TUCK*w[:,None];np_+=(w>.5).sum();W1=np.zeros(len(m['P']))
        # and only with cloth all the way round it: a string is a closed tube without a rim, and the skin under strings and bows was cut out
        nn_=np.zeros((len(uq),3));np.add.at(nn_,inv,m['N'][box]);nn_/=np.linalg.norm(nn_,axis=1,keepdims=True)+1e-12;c_=np.nonzero(np.bincount(inv,w,len(uq))>0)[0]
        if len(c_):
            e1=np.cross(nn_[c_],np.where(np.abs(nn_[c_][:,[1]])<.9,[[0.,1,0]],[[1.,0,0]]));e1/=np.linalg.norm(e1,axis=1,keepdims=True);e2=np.cross(nn_[c_],e1);all_=np.zeros(len(uq),bool);all_[c_]=1
            for a_ in np.arange(8)*np.pi/4:all_[c_]&=dist(uq[c_]+.014*(np.cos(a_)*e1+np.sin(a_)*e2),cov.astype('f4'))<.010
            w=w*all_[inv]
        if lace:w=w*(dist(uq,np.concatenate(lace).astype('f4'))>.007)[inv]   # and the skin stays under what has holes
        W1[box]=w;hid=(W1[m['T']]>.97).all(1);hid=really_under(m,hid,suit);m['T']=m['T'][~hid];nh_+=hid.sum()
    print('skin vertices tucked under the suit',np_,'hidden triangles dropped',nh_)
    m=body[0];cw=np.concatenate([m['WT'][:,TT] for m in body]);print('new chest: most weight',cw.max(0).round(2),'vertices moved',(cw.max(1)>.04).sum())
    if SL:
        for m in body:
            m['P']=unshear(m['P'])
            if 'PF' in m:m['PF']=unshear(m['PF'])
        for m in keep:m['P']=unshear(m['P']) if m['i']==C['neck'] or (SL and m is hand) else m['P0']
    if CHN==1:import neckout;neckout.out([m for m in body if m['suit']],[m for m in body if not m['suit']]+[m for m in keep if m['i']==C['neck']],sho.poses(CHN,24)[:8])   # (her neck slopes the most)
    samebones(keep,body)
    lend(keep,body,A) if 'HANDS' in C else None;keep=keep+finalp.rigid(CHN,0,C['nodes']);return ms,keep,body,G,A,tint
skin_of=lambda body:[dict(P=m['P'],T=m['T'],suit=m['suit']) for m in body]
if __name__=='__main__':
    ms,keep,body,G,A,tint=main();pickle.dump((ms,keep,body,G),open(S+'/b%d%s.pkl'%(CHN,TAG),'wb'))
    from olnk import build_pack
    pickle.dump(skin_of(body),open(S+'/fit%s.pkl'%TAG,'wb'))
    parts=list(pack_parts(Olnk.open(ROOT).child(4).bytes(46+39*CHN)));
    if os.environ.get('SUIT','').endswith('_323'):
        import lining;A['tex']=[(h,lining.even(b,h[1],h[2]),x) if tuple(h[:3])==(15,128,512) else (h,b,x) for h,b,x in A['tex']]
    if CHN==6:import hairline;from lib import dxt;parts[0]=hairline.model(parts[0],dxt)
    import shrink
    body=[m for m in body if len(m['T'])];us={m['texi'] for m in body if m['suit']};LIM=3260000;todo=sorted({m['texi'] for m in body},key=lambda t:(t in us,-len(A['tex'][t][1])));A['tex']=list(A['tex'])
    while True:
        q=list(parts);v=write(parts[0],ms,keep,body,G,A,tint);q[0]=v;n=len(build_pack(q))
        if n<=LIM:break
        over=n-LIM
        if writevmx.LIGHT and over>.74*sum(len(A['tex'][t][1]) for t in todo):writevmx.LIGHT=False;print('  too big by %d: without the fresh light at the thighs'%over);continue
        while over>0:
            t=todo.pop(0);h,b,x=A['tex'][t];h2,b2,e=shrink.halve(h,b);A['tex'][t]=(h2,b2,x);over-=len(b)-len(b2);print('  halved',t,'suit' if t in us else 'skin',h[1:3],'mean error %.1f of 255'%e)
    open(S+'/new%d%s.vmx'%(CHN,TAG),'wb').write(v);pickle.dump((ms,keep,body,G),open(S+'/b%d%s.pkl'%(CHN,TAG),'wb'));parts[0]=v;print('pack',len(build_pack(parts)))
