# SPDX-License-Identifier: GPL-3.0-or-later
"""gap.py CH TAG: how far strings stand OFF the skin (and sink under it) in the stance and in 30 moves"""
import os,sys,pickle
CH_,tag=sys.argv[1:3] if __name__=='__main__' else (os.environ['CH'],'');os.environ['CH']=CH_;sys.path[:0]=['.','g']
from pose import *
import snug,sho
def strings(su):
    P,T=snug.join(su,'P');_,first,iv=np.unique(np.round(P,5),axis=0,return_index=True,return_inverse=True);iv=iv.ravel();U=P[first];G=iv[T]
    e=U[G][:,[1,2,0]]-U[G];l=np.linalg.norm(e,axis=2);w=np.linalg.norm(np.cross(e[:,0],e[:,1]),axis=1)/(l.max(1)+1e-9)
    k=np.zeros(len(U),bool);k[G[w>.0068].ravel()]=1;return np.nonzero(~k[iv]&(P[:,1]>1.15))[0],np.nonzero(k[iv]&(P[:,1]>1.05))[0]
def gaps(b,n=30):
    su=[m for m in b[2] if m['suit'] and len(m['T'])];sk=[dict(P=m['PF'],N=m['N'][:len(m['PF'])],WT=m['WT'][:len(m['PF'])],T=m['TF']) for m in b[2] if not m['suit']]+[m for m in b[1] if 'WT' in m]
    P=np.concatenate([m['P'] for m in su]);W=np.concatenate([m['WT'] for m in su]);i=strings(su)[int(os.environ.get('CLOTH','0'))];r=[]
    for f in sho.poses(int(CH_),n):
        A=posed([dict(P=P[i],N=P[i]*0,WT=W[i])],f)[0]['P'];h,_,_=snug.heights([dict(P=A)],posed(sk,f));r.append(h*1e3)
    return P[i],np.array(r)
if __name__=='__main__':
    P,r=gaps(pickle.load(open('b%s%s.pkl'%(CH_,tag),'rb')))
    for nm,x in(('stance',r[:4]),('moves',r[4:])):print(tag,nm,'off the skin mm: median %.1f, 90%% %.1f, 99%% %.1f, most %.1f; more than 5 mm off: %.0f%%; under: %.1f%%'%(np.median(x),*np.percentile(x,(90,99)),x.max(),100*(x>5).mean(),100*(x<-.4).mean()))
    m=np.median(r[:4],0);b=np.round(P/[.05,.05,.1]).astype(int)
    for c in np.unique(b[m>5],axis=0):
        k=(b==c).all(1)&(m>5);print('    off at x %+.2f y %.2f z %+.1f: %d of %d points, %.0f mm'%(*(c*[.05,.05,.1]),k.sum(),(b==c).all(1).sum(),m[k].max()))
