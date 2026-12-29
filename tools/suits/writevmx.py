# SPDX-License-Identifier: GPL-3.0-or-later
import os
from pose import *
import pickle,time
from olnk import build_pack
def facing(P,N,T,wind):
    """which triangles to turn so the game draws them (it leaves out backs): the way their normals point; on a ribbon, whose normals
    look sideways, the way the piece they are joined to does, or every other one of them would be missing"""
    T=np.asarray(T).reshape(-1,3);f=np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]]);n=N[T].sum(1);l=np.linalg.norm(f,axis=1);c=(f*n).sum(1)*wind/(l*np.linalg.norm(n,axis=1)+1e-20)
    turn=c<0;_,g=np.unique(np.round(P,5),axis=0,return_inverse=True);g=g.ravel()[T];ok=(g[:,0]!=g[:,1])&(g[:,1]!=g[:,2])&(g[:,2]!=g[:,0]);e={}
    for k in np.nonzero(ok)[0]:
        for i in range(3):a,b=g[k][i],g[k][(i+1)%3];e.setdefault((min(a,b),max(a,b)),[]).append((k,a<b))
    near={}
    for q in e.values():
        if len(q)==2:(a,u),(b,v)=q;near.setdefault(a,[]).append((b,u==v));near.setdefault(b,[]).append((a,u==v))
    seen=np.zeros(len(T),bool);n_=0
    for k in near:
        if seen[k]:continue
        seen[k]=True;side={k:False};todo=[k]
        while todo:
            a=todo.pop()
            for b,odd in near[a]:
                if not seen[b]:seen[b]=True;side[b]=side[a]^odd;todo.append(b)
        i=np.array(list(side));q=np.array([side[a] for a in i]);w=(np.where(q,-c[i],c[i])*l[i]).sum();want=q if w>=0 else ~q
        soft=np.abs(c[i])<SOFT;n_+=int((turn[i]!=want)[soft].sum());turn[i]=np.where(soft,want,turn[i])
    if n_:print('turned with their neighbours:',n_,'of',len(T))
    return turn
SOFT=float(os.environ.get('SOFT','1.1'))
MOST=float(os.environ.get('MOST','32'))
def relit(body,wind,reach=.022):
    """the light on cloth follows the way its drawn side really faces about there: up to 18 degrees off stays as it is, from MOST on it
    is the cloth's own, between them a mix: where the cloth was fitted
    to another body beside the bust, and on a frill that stands up, it was 60 to 160 off, which showed as dark shards. Only where that brings
    it nearer to the point's own faces (on a thin edging the cloth about it is its other side). Where the two
    sides of a sheet lie together (they cancel) nothing is changed"""
    L_=[x for x in body if x['suit'] and len(x['T'])];O_=np.cumsum([0]+[len(x['P']) for x in L_]);P=np.concatenate([np.asarray(x['P'],float) for x in L_]);N=np.concatenate([np.asarray(x['N'],float) for x in L_])   # (all pieces at once: at a seam both sides must keep the same light)
    T=np.concatenate([np.asarray(x['T']).reshape(-1,3)+a for x,a in zip(L_,O_)]);import io,contextlib
    with contextlib.redirect_stdout(io.StringIO()):
        for x in L_:x['turned']=facing(x['P'],x['N'],x['T'],wind)   # (which side is drawn is settled by the light it came with, not by what is put right here)
    turn=np.concatenate([x['turned'] for x in L_])
    f=np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]])/2*wind;f[turn]*=-1;_,g_=np.unique(np.round(P,5),axis=0,return_inverse=True);g_=g_.ravel();A=np.linalg.norm(f,axis=1);c=P[T].mean(1);own=np.zeros_like(P,dtype=float);size=np.zeros(len(P))
    for k in range(3):np.add.at(own,g_[T[:,k]],f);np.add.at(size,g_[T[:,k]],A)
    u=np.unique(T);n=N[u]/(np.linalg.norm(N[u],axis=1)[:,None]+1e-12);out=np.array(N,float);m=0;most=np.radians(MOST)
    for q in np.array_split(np.arange(len(u)),len(u)//400+1):
        w=np.clip(1-((P[u[q]][:,None]-c)**2).sum(2)/reach**2,0,1);g=w@f;l=np.linalg.norm(g,axis=1);t=w@A;g/=l[:,None]+1e-15;o=own[g_[u[q]]]/(size[g_[u[q]]][:,None]+1e-15)
        d=(n[q]*g).sum(1);a=np.arccos(np.clip(d,-1,1));k=(l>.5*t)&((o*g).sum(1)>.2)&(a>np.radians(18))
        y=np.clip((a-np.radians(18))/(most-np.radians(18)),0,1)[:,None];v=n[q]*(1-y)+g*y;v/=np.linalg.norm(v,axis=1)[:,None]+1e-12;O=o/(np.linalg.norm(o,axis=1)[:,None]+1e-12);turn_=lambda z:np.arccos(np.clip((z*O).sum(1),-1,1));k&=turn_(v)<turn_(n[q])-np.radians(8);out[u[q][k]]=v[k]/np.linalg.norm(v[k],axis=1)[:,None];m+=int(k.sum())
    if m:print('light kept to the cloth at',m,'of',len(u),'points')
    for x,a,b in zip(L_,O_,O_[1:]):x['N']=out[a:b]
def strips(tris):
    """greedy strip for one index list; joins keep each triangle's side"""
    tris=[tuple(t) for t in tris if len(set(t))==3];E={}
    for i,t in enumerate(tris):
        for a,b in((0,1),(1,2),(2,0)):E.setdefault((t[a],t[b]),[]).append(i)
    used=[False]*len(tris);out=[]
    for s0 in range(len(tris)):
        if used[s0]:continue
        best=None
        for r in range(3):
            t=tris[s0];st=[t[r],t[(r+1)%3],t[(r+2)%3]];loc=[s0];seen={s0}
            while True:
                a,b=st[-2],st[-1]
                # triangle n of a strip is (a,b,c) when even, (b,a,c) when odd
                e=(a,b) if (len(st)-2)%2==0 else (b,a);nx=next((i for i in E.get(e,()) if not used[i] and i not in seen),None)
                if nx is None:break
                t2=tris[nx];c=next(v for v in t2 if v not in e);st.append(c);seen.add(nx);loc.append(nx)
            if best is None or len(loc)>len(best[1]):best=(st,loc)
        for i in best[1]:used[i]=True
        st=best[0]
        if out:
            out+=[out[-1],st[0]]
            if len(out)%2==1:out.append(st[0])
        out+=st
    return out
NECKMESH={2:1,15:2,1:10,8:4,6:1}.get(CH,18)
LIGHT=CH!=2   # (mk.py turns it off for a suit that would not fit in the game's place for a costume)
def write(m,ms,keep,body,G,A,tint):
    u=lambda o:struct.unpack_from('<I',m,o)[0];cnt=struct.unpack_from('<3H',m,0xc);tot=sum(cnt)
    recs=[struct.unpack_from('<10I',m,u(0x2c)+0x28*k) for k in range(tot)];mb,nb,vb,jb=u(0x1c),u(0x24),u(0x18),u(0x40);nm_,nj=struct.unpack_from('<H',m,0x14)[0],struct.unpack_from('<H',m,0x12)[0]
    kept={}
    for x in keep:kept.setdefault(x['i'],[]).append(x)
    for x in body:   # a point that is not a number is not drawn: never write such a suit
        a=np.unique(x['T'])
        for f in('P','N','WT','UV'):
            if len(a) and not np.isfinite(x[f][a]).all():raise SystemExit('BROKEN CLOTH: %s of a piece with texture %d is not a number at %d points'%(f,x['texi'],(~np.isfinite(x[f][a])).any(1).sum()))
    assert any(x['suit'] and len(x['T']) for x in body),'no cloth at all'
    texs=sorted({x['texi'] for x in body});groups=[]
    for suit in(False,True):
        for t in texs:
            for see in(0,1):
                l=[x for x in body if x['suit']==suit and x['texi']==t and len(x['T']) and int(bool(x['suit'] and x.get('blend')))==see]
                if l:groups.append((suit,t,l,see))
    groups.sort(key=lambda g:g[3]);NS=sum(1 for g in groups if not g[3])   # the see-through ones last
    # ---- vertices
    V={};R0={i:g for i,g in G.items()}
    def infl(x,a):
        if a<len(x.get('skin',())) and a<x.get('orig_n',1<<30):return tuple((*f.position,f.weight,*f.normal,f.bone) for f in x['skin'][a])
        w=x['WT'][a];o=[]
        b=np.argsort(-w)[:3];b=[i for i in b if w[i]>1e-4];n=x['N'][a]/(np.linalg.norm(x['N'][a])+1e-12);s=sum(w[i] for i in b)
        for i in b:
            R,t=R0[i];q=w[i]/s;o.append((*((x['P'][a]-t)@R.T*q),q,*(n@R.T*q),int(i)))
        return tuple(o)
    def vert(x,a,new):
        n=x['N'][a]/(np.linalg.norm(x['N'][a])+1e-12);c=(0xff000000|sum(int(round(min(1,q)*255))<<h for q,h in zip(x['vc'][a],(16,8,0))) if 'vc' in x else 0xffffffff) if new else 0xffffffff if 'col' not in x or a>=len(x['col']) else int((lambda q:(q[3]<<24)|(q[0]<<16)|(q[1]<<8)|q[2])([int(round(v*255)) for v in x['col'][a]]))
        k=(tuple(tuple(np.float32(e) if j<7 else e for j,e in enumerate(f)) for f in infl(x,a)),c,tuple(np.float32(x['UV'][a])));V.setdefault(k,(x['P'][a],n));return k
    def tris(l,new):
        o=[]
        for x in l:
            ks={};turn=(x['turned'] if 'turned' in x and len(x['turned'])==len(x['T']) else facing(x['P'],x['N'],x['T'],WIND)) if new else None
            for h,t in enumerate(x['T']):
                p=[]
                for a in t:
                    if a not in ks:ks[a]=vert(x,a,new)
                    p.append(ks[a])
                if new:
                    if turn[h]:p=[p[1],p[0],p[2]]
                o.append(p)
        return o
    # which way kept triangles face, from the original head and hands
    s=0
    for x in keep:
        if x['skinned']:
            P=x['P'][x['T']];f=np.cross(P[:,1]-P[:,0],P[:,2]-P[:,0]);s+=np.sign((f*x['N'][x['T']].sum(1)).sum(1)).sum()
    WIND=1 if s>0 else -1;print('original winding against normals',s,'of',sum(len(x['T']) for x in keep))
    if not(os.environ.get('CH')=='2' and os.environ.get('SUIT','').endswith('leifang_90')):relit(body,WIND)   # (Taki's 90 stays as it was found right)
    new=[(3 if False else suit,t,tris(l,True)) for suit,t,l,_ in groups];old={k:tris([x for x in l],False) for k,l in kept.items() if l[0]['skinned']}
    LN=[];seen=set()
    for x in body:
        for c in x.get('lines',[]):
            if id(c) not in seen:seen.add(id(c));LN.append((x,c));[vert(x,a,True) for a in c['R']]
    TS=[]
    for x in body:
        if 'tassels' in x and not any(x['tassels'] is c for _,c in TS):TS.append((x,x['tassels']));[vert(x,a,True) for a in x['tassels']['R'].ravel()]
    SK=[(x,x['skirt']) for x in body if 'skirt' in x][:1];[vert(x,a,True) for x,c in SK for a in (*c['R'].ravel(),*c['legs'])]
    WR_=[];own_={id(x) for x in keep}
    if os.environ.get('WRAP','1')=='1' and os.environ.get('LIVE','1')=='1':
        import wrap,mush
        WR_=wrap.plan(body,keep);reg=lambda x,a,new_=None:(vert(x,a,id(x) not in own_),0)[1];wrap.pack(WR_,reg);mush.block(body,reg,rides=wrap.rides(WR_),light=LIGHT)   # (the skin under cloth is in no triangle: its points get their numbers here)
    order=sorted(V,key=lambda k:(min(len(k[0]),4),len(k[0])));ID={k:i for i,k in enumerate(order)};assert len(order)<65536
    counts=[sum(min(len(k[0]),4)==n for k in order) for n in(1,2,3,4)]
    def smooth_block():
        import mush
        if os.environ.get('LIVE','1')!='1':return b''
        import wrap
        return mush.block(body,lambda x,a:ID[vert(x,a,True)],rides=wrap.rides(WR_),light=LIGHT)+wrap.pack(WR_,lambda x,a,_:ID[vert(x,a,id(x) not in own_)])
    def cord_block():
        import cord   # the strap the game pulls tight each frame: its points, and the skin near it
        out_=b''
        for x in body:
            for c in x.get('cords',[]):
                R=c['R'];path=x['P'][R].mean(1);t=[]
                if not np.isin(R,x['T']).all():print('STRAP LOST: hidden by another layer');continue
                for y,new_ in [(y,True) for y in body if not y['suit']]+[(y,False) for y in keep if y['skinned']]:
                    for q in cord.near_tris(y['P'],np.asarray(y['T']),path):
                        q=[ID[vert(y,a,new_)] for a in q]
                        if len(set(q))==3:t.append(q)
                b=cord.block(np.array([[ID[vert(x,a,True)] for a in q] for q in R]),c['held'],np.array(t),c['radius'],c['wide']);out_+=b+bytes(-len(b)%4);print('live strap: %d rings, %d skin triangles, %d bytes'%(len(path),len(t),len(b)))
        import ride
        for x,c in LN:
            path=x['P'][c['R']];t=[];drawn={id(y['S0']):(y,set(np.unique(y['T']).tolist())) for y in body if y['suit'] and 'S0' in y and len(y['T'])}
            both=[y for y in body if y['suit'] and 'S0' in y and len(y['T'])]
            def num(y,a,node=False):
                a=int(a)
                if node:return ID[vert(x,a,True)]
                for z in both:   # (a piece may have been parted in two for its see-through half)
                    if z['i']==y['i'] and len(z['S0'])==len(y['S0']) and z['texi']==y['texi']:
                        k=vert(z,a,True) if a in drawn[id(z['S0'])][1] or a in used_(z) else None
                        if k is not None and k in ID:return ID[k]
                return None
            for y,new_ in [(y,True) for y in body if not y['suit']]+[(y,False) for y in keep if y['skinned']]:
                for q in cord.near_tris(y['P'],np.asarray(y['T']),path):
                    q=[ID[vert(y,a,new_)] for a in q]
                    if len(set(q))==3:t.append(q)
            b=ride.pack(x,c,num,np.array(t));n=struct.unpack_from('<4H3fI',b,8);out_+=b+bytes(-len(b)%4);print('live strap: rides %d points, %d of %d vertices bound, %d skin triangles, %d bytes'%(n[0],int(n[4]),sum(len(q[1]) for q in c['bound']),n[3],len(b)))
        for x,c in TS:
            import fringe
            both=[y for y in body if y['suit'] and 'S0' in y and len(y['T'])]
            def num(y,a,node=False):
                a=int(a)
                if node:return ID[vert(x,a,True)]
                for z in both:
                    if z['i']==y['i'] and len(z['S0'])==len(y['S0']) and z['texi']==y['texi'] and a in used_(z):return ID.get(vert(z,a,True))
                return None
            p=x['P'][c['R']].reshape(-1,3);t=[]
            for y in body:
                if not y['suit'] and len(y['T']):
                    T=np.asarray(y['T']);mid=y['P'][T].mean(1);k=(np.sqrt(((mid[:,None]-p[None,::2])**2).sum(2)).min(1)<.07)&(mid[:,2]>.02)
                    for q in T[k]:
                        q=[ID[vert(y,a,True)] for a in q]
                        if len(set(q))==3:t.append(q)
            b=fringe.pack(x,c,num,np.array(t).reshape(-1,3));out_+=b+bytes(-len(b)%4);print('live fringe: %d strands, %d skin triangles, %d bytes'%(len(c['R']),len(t),len(b)))
        for x,c in SK:
            import skirt
            both=[y for y in body if y['suit'] and 'S0' in y and len(y['T'])]
            def num(y,a,node=False):
                a=int(a)
                if node:return ID[vert(x,a,True)]
                for z in both:
                    if z['i']==y['i'] and len(z['S0'])==len(y['S0']) and z['texi']==y['texi'] and a in used_(z):return ID.get(vert(z,a,True))
                return None
            b=skirt.pack(x,c,num);out_+=b+bytes(-len(b)%4);print('live skirt: %d of %d points, %d bytes'%(struct.unpack_from('<I',b,16)[0],sum(len(q[1]) for q in c['bound']),len(b)))
        return out_
    US={}
    def used_(z):
        if id(z) not in US:US[id(z)]=set(np.unique(z['T']).tolist())
        return US[id(z)]
    out=bytearray()
    def align(n):out.extend(bytes(-len(out)%n));return len(out)
    def put(raw,n=4):
        at=align(n);out.extend(raw);return at
    U=lambda at,v:struct.pack_into('<I',out,at,v)
    put(m[:0x4c]);assert u(0x2c)==0x4c
    free=[k for k in range(cnt[0]) if k not in kept and recs[k][0]&4][:NS];ex=NS-len(free)
    src=[('old',k) for k in range(cnt[0])]+[('new',len(free)+i) for i in range(ex)]+[('new',i) for i in range(NS,len(new))]+[('old',k) for k in range(cnt[0],tot)]
    for i,k in enumerate(free):src[k]=('new',i)
    print('pieces',tot,'->',len(src));struct.pack_into('<3H',out,0xc,cnt[0]+ex,cnt[1]+len(new)-NS,cnt[2])
    rx=put(bytes(0x28*len(src)));U(0x2c,rx);U(0x30,rx+0x28*(cnt[0]+ex));U(0x34,rx+0x28*(cnt[0]+ex+cnt[1]+len(new)-NS))
    sx=put(m[u(0x20):u(0x38)]);U(0x20,sx);kx=put(bytes(0x1c)+smooth_block()+cord_block());U(0x38,kx);wx=put(bytes(8));U(0x28,wx)
    nx=put(m[nb:mb],0x10);U(0x24,nx);mx=put(m[mb:mb+0x50*nm_]);U(0x1c,mx);U(wx+4,mx)
    skinmat=(recs[NECKMESH][3]-mb)//0x50;used={(recs[k][3]-mb)//0x50 for k in kept}|{skinmat}
    fm=[i for i in range(nm_) if i not in used][:len(new)];MI=fm+[nm_+i for i in range(len(new)-len(fm))];NM=nm_+len(new)-len(fm)
    if NM>40 and not any((recs[k][3]-mb)//0x50==skinmat for k in kept):   # the neck's own is then held by emptied pieces only
        used.discard(skinmat);fm=[i for i in range(nm_) if i not in used][:len(new)];MI=fm+[nm_+i for i in range(len(new)-len(fm))];NM=nm_+len(new)-len(fm);print('the neck\'s old material used again')
    if NM>40:   # over the game's 40: pieces alike in kind and texture share one
        ky=[(k>=NS,bool(x[0]),x[1]) for k,x in enumerate(new)];uq=list(dict.fromkeys(ky));fm=fm[:len(uq)];sl=fm+[nm_+i for i in range(len(uq)-len(fm))];MI=[sl[uq.index(k)] for k in ky];NM=nm_+len(uq)-len(fm);print('materials shared:',len(new),'pieces,',len(uq),'kinds')
    assert NM<=40,NM;struct.pack_into('<H',out,0x14,NM)
    put(bytes(0x50*(NM-nm_)));print('materials',nm_,'->',NM)
    for kk,(suit,t,_) in enumerate(new):
        q=bytearray(m[mb+0x50*skinmat:mb+0x50*(skinmat+1)])
        if kk>=NS:struct.pack_into('<I',q,4,1)
        if not suit:
            c=list(struct.unpack_from('<8f',q,32))
            for k in range(3):c[k]*=tint[k];c[4+k]*=tint[k]
            struct.pack_into('<8f',q,32,*c)
            c=list(struct.unpack_from('<3f',q,64));struct.pack_into('<3f',q,64,*(c[k]*tint[k] for k in range(3)))   # the shine is multiplied by the texture too
        out[mx+0x50*MI[kk]:mx+0x50*MI[kk]+0x50]=q
    for k in range(NM):
        o=mx+0x50*k
        for f in(20,24,28):
            v,=struct.unpack_from('<I',out,o+f)
            if v:U(o+f,v-u(0x20)+sx)
    cx=put(b''.join(struct.pack('<I2f',k[1],*k[2]) for k in order),0x10)
    st=b''.join(struct.pack('<8f',*V[k][0],1.,*V[k][1],1.) for k in order)+bytes(1024);s1=put(st,0x10);s2=put(st,0x10);inf=bytearray()
    for i,k in enumerate(order):
        f=k[0]
        for e,z in enumerate(f):
            b=z[7]
            if e==len(f)-1 and len(f)>=4:b|=((len(order[i+1][0]) if i+1<len(order) else 10)-len(f))<<8
            inf+=struct.pack('<7fI',*z[:7],b)
    inf+=b'\xff'*16+bytes(16)+bytes(384);ix_=put(bytes(inf),0x10);struct.pack_into('<7I',out,kx,*counts,ix_,s1,s2)
    ni=0;BUF={}
    for r,(kd,k) in enumerate(src):
        if kd=='new':
            sq=strips([[ID[v] for v in t] for t in new[k][2]]);f=[4,len(sq),nx,mx+0x50*MI[k],put(struct.pack('<%dH'%len(sq),*sq),0x10),cx,s1,s2,0,0];ni+=len(sq)
        else:
            f=list(recs[k]);f[2]+=nx-nb;f[3]=f[3]+mx-mb if k in kept else mx+0x50*skinmat
            if f[0]&4:
                T=[[ID[v] for v in t] for t in old.get(k,[])];sq=([v for t in T for v in t] or [0,0,0]) if f[0]&0x10000 else (strips(T) or [0,0,0]);f[1]=len(sq);f[4]=put(struct.pack('<%dH'%len(sq),*sq),0x10);f[5:8]=[cx,s1,s2]
            else:
                old_ix=struct.unpack_from('<%dH'%f[1],m,recs[k][4])
                if k in kept:
                    nv=max(old_ix)+1;b=put(m[recs[k][5]:recs[k][5]+40*nv],0x10);sq=old_ix
                else:b=put(m[recs[k][5]:recs[k][5]+40],0x10);sq=[0,0,0]
                assert not recs[k][6] and not recs[k][7];BUF[recs[k][5]]=b;f[8]=BUF.get(recs[k][8],b)
                f[5]=b;f[1]=len(sq);f[4]=put(struct.pack('<%dH'%len(sq),*sq),0x10);f[9]=put(m[recs[k][9]:recs[k][9]+16],0x10)
        struct.pack_into('<10I',out,rx+0x28*r,*f)
    jx=put(m[jb:jb+64*nj],0x10);U(0x40,jx)
    # ---- textures: the original table first (unused ones made tiny), then the suit's and skin's
    n=u(vb+8);ent=[list(struct.unpack_from('<9I',m,vb+0x14+36*i)) for i in range(n)];need=set()
    for k in kept:
        for q in range(3):
            v=u(recs[k][3]+8+4*q)
            if v:need.add((v-vb-0x14)//36)
    N=n+len(texs);pal=[i for i in need if ent[i][5]==11];tab=0x14+36*N;pend=tab+12*len(pal);pd=(pend+15)&~15;data=bytearray();base=(pd+0x400*len(pal)+127)&~127;E=[];tiny=len(data);data+=bytes(128);memo={}
    size=lambda e:{12:.5,14:1,15:1,11:1}[e[5]]*(e[3]&0xffff)*(e[3]>>16)*sum(.25**k for k in range(max(e[7],1)))   # (with its smaller versions: some of Mina's, Xianghua's and Ivy's have one)
    dsc=bytearray();pdt=bytearray()
    for i,e in enumerate(ent):
        e=list(e)
        if i in need:
            if e[4] not in memo:memo[e[4]]=len(data);data+=m[vb+e[4]:vb+e[4]+int(size(e))];data+=bytes(-len(data)%128)
            if e[5]==11:
                po=u(vb+e[0]);e[0]=tab+len(dsc);dsc+=struct.pack('<3I',pd+len(pdt),0x100,0);pdt+=m[vb+po:vb+po+0x400]
            e[4]=base+memo[e[4]]
        else:e=[0,e[1],0,0x40004,base+tiny,12,0x40004,1,0]
        E.append(e)
    for t in texs:
        h,b,_=A['tex'][t];E.append([0,0x2409,0,h[2]<<16|h[1],base+len(data),h[0],h[2]<<16|h[1],1,0]);data+=b;data+=bytes(-len(data)%128)
    pass
    bk=m[vb:vb+8]+struct.pack('<3I',N,0x14,pend)+b''.join(struct.pack('<9I',*e) for e in E)+dsc;bk+=bytes(pd-len(bk))+pdt;bk+=bytes(base-len(bk))+data
    bx=put(bk,0x400);U(0x18,bx)
    for k in range(nm_):
        if k in MI:continue
        for q in range(3):
            v=u(mb+0x50*k+8+4*q)
            if v:U(mx+0x50*k+8+4*q,v-vb+bx)
    for k,(suit,t,_) in enumerate(new):U(mx+0x50*MI[k]+8,bx+0x14+36*(n+texs.index(t)))
    sp=u(0x48);U(0x48,put(m[sp:sp+0x28],0x10));na=u(0x44);nmx=put(m[na:],4);U(0x44,nmx)
    for i in range(nj):
        p,=struct.unpack_from('<I',m,jb+64*i+0x2c)
        if p:U(jx+64*i+0x2c,p-na+nmx)
    align(0x80);print('vertices',len(order),counts,'indices added',ni,'influence entries',len(inf)//32,'textures',len(data),'model',len(out),'was',len(m));return bytes(out)
if __name__=='__main__':
    t0=time.time();ms,keep,body,G=pickle.load(open(S+'/b4.pkl','rb'));pk=Olnk.open(ROOT).child(4).bytes(46+39*5);parts=pack_parts(pk)
    A=dxc.load(S+'/s86.dxc');tint=next(m['tint'] for m in body if 'tint' in m);v=write(parts[0],ms,keep,body,G,A,tint);open(S+'/new.vmx','wb').write(v)
    parts=list(parts);parts[0]=v;p=build_pack(parts);open(S+'/new.pack','wb').write(p);print('pack',len(p),'was',len(pk),'round trip of the original',build_pack(pack_parts(pk))==pk,'secs',round(time.time()-t0,1))
