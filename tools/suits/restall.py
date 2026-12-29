# SPDX-License-Identifier: GPL-3.0-or-later
from pose import *
def rest_all(ms):
    """rest (R,t) of every joint in the skinned stream's space, from the records; the helpers and swings from the vertices"""
    G=dict(REST)
    for _ in range(12):
        for i in range(21,NJ):
            j=js[i];p=j['par']
            if i in G or j['name']=='VMX.' or p not in G or p==i:continue
            L=rest_local(j['ang']);G[i]=(L@G[p][0],j['t']@G[p][0]+G[p][1])
    return G
if __name__=='__main__':
    nm,J,ms=sc2(5,0);G=rest_all(ms)
    P=[];S_=[]
    print('unplaced',[(i,js[i]['name'],js[i]['par']) for i in range(NJ) if i not in G and js[i]['name']!='VMX.'])
    G.update({i:(np.eye(3),np.zeros(3)) for i in range(NJ) if i not in G})
    for m in ms:
        if m['skinned']:P+=list(m['P']);S_+=m['skin']
    P=np.array(P);res={0:[],1:[]};bad={}
    for p,s in zip(P,S_):
        for md in(0,1):
            q=sum((np.array(f.position)*(1 if md==0 else f.weight))@G[f.bone][0]+G[f.bone][1]*f.weight for f in s);res[md].append(np.abs(q-p).max())
        for f in s:bad.setdefault(f.bone,[]).append(res[0][-1])
    for md in res:print('premultiplied' if md==0 else 'plain','mean mm',1e3*np.mean(res[md]),'max',1e3*np.max(res[md]))
    print('joints in worst vertices',sorted(((round(1e3*np.median(v),1),nm[b],js[b]['type'],js[b]['q'].round(2).tolist()) for b,v in bad.items()),reverse=True)[:25])
    print('fit vs records',sorted(((round(1e3*np.abs(J[n][0]-G[ix[n]][1]).max(),2),round(np.abs(J[n][1]-G[ix[n]][0]).max(),3),n) for n in J if ix[n] in G),reverse=True)[:12])
