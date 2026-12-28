#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes what the game reads (runtime/sc2_suits.cpp): suits.pack from every suit in made/, and a root.olk with places for
them. Run by make_suits.py.
  swimsuit.py install FOLDER
  swimsuit.py root BASE.olk suits.pack OUT.olk     the root.olk alone, again"""
import os,sys,subprocess,struct,pickle,time
H=os.path.dirname(os.path.abspath(__file__));os.chdir(H);sys.path[:0]=[H,H+'/g'];
SC=os.environ.get('SC2_ROOT');WHO={'sophitia':(5,'helena'),'taki':(2,'leifang'),'cassandra':(15,'leifang'),'mina':(1,'leifang'),'xianghua':(8,'leifang'),'ivy':(6,'helena')}   # fighter: (place of the costumes in the file, body)
GAME={'sophitia':6,'taki':3,'cassandra':23,'mina':2,'ivy':11,'xianghua':13}   # the game's own character numbers (its table at 0x19F430: number to place)
rows=[l.split('\t') for l in open('suits.tsv',encoding='latin-1').read().split('\n') if l]
SLOT=3344384   # a costume's place in the game's file; the game has 3,538,944 bytes for one (MODEL_MORE, runtime/sc2_hooks.c) with what goes after it
PW,PH=144,288   # the picker's pictures
def install(play):
    """suits.pack (every suit in made/, with its picture) and a root.olk with places for 13 at a time, for the game's
    suit picker (runtime/sc2_suits.cpp says the format)"""
    from olnk import Olnk,pack_parts
    from mark import mark,own
    import numpy as np
    from PIL import Image
    olk=os.path.join(play,'swimsuits-root.olk');pack=os.path.join(play,'suits.pack')
    c=Olnk.open(SC).child(4);assert c.count==982
    WHO={w:v for w,v in globals()['WHO'].items() if any(x.startswith(w+'_') and x.endswith('.vmx') for x in os.listdir('made'))}   # (only fighters who have suits)
    names={(r[1],int(r[2])):r[3] for r in rows};who=[];suits=[];big=[]
    for w,(n,girl) in WHO.items():
        q=pack_parts(c.bytes(46+39*n));rest=b''.join(p+bytes(-len(p)%128) for p in q[1:]);ends=np.cumsum([len(p)+-len(p)%128 for p in q[1:]]).astype('<u4').tobytes();who.append((w,GAME[w],len(q)-1,ends,rest))
        for k in sorted(int(x[len(w)+1:-4]) for x in os.listdir('made') if x.startswith(w+'_') and x.endswith('.vmx')):
            f='made/%s_%d.vmx'%(w,k);z=os.path.getsize(f)
            if 128+z+127+len(rest)>SLOT:big.append('%s %d'%(w,k));continue
            suits.append((len(who)-1,k,f,z,next(p for p in('made/%s_%d.png'%(w,k),'suits/%s_%d.png'%(w,k)) if os.path.exists(p)),names[girl,k]))
    with open(pack+'.new','wb') as g:
        at=24+40*len(who)+64*len(suits);fr=[];sr=[]
        def add(d):
            nonlocal at
            o=at;g.seek(o);g.write(d);at+=len(d);return o
        for w,ch,parts,ends,rest in who:fr.append(struct.pack('<16sIIQII',w.capitalize().encode(),ch,parts,add(ends+rest),len(rest),0))
        hers={i:own(WHO[w[0]][0]) for i,w in enumerate(who)}
        for i,k,f,z,p,name in suits:
            b=bytearray(open(f,'rb').read());mark(b,WHO[who[i][0]][0],hers[i])
            m=Image.open(p).convert('RGB').crop((740,100,1140,900)).resize((PW,PH),Image.LANCZOS);r=np.asarray(m).astype('u2');px=((r[...,0]>>3)<<11|(r[...,1]>>2)<<5|r[...,2]>>3).astype('<u2').tobytes()
            sr.append(struct.pack('<IIQQII32s',i,k,add(bytes(b)),add(px),z,0,name.encode()[:31]))
        g.seek(0);g.write(b'SC2SUIT1'+struct.pack('<4I',len(suits),len(who),PW,PH)+b''.join(fr)+b''.join(sr))
    os.replace(pack+'.new',pack);places(os.environ.get('SC2_BASE') or SC,[w[1] for w in who],olk)
    print('%s: %d suits, %.0f MB%s'%(pack,len(suits),os.path.getsize(pack)/1e6,'; too large, left out: '+', '.join(big) if big else ''))
def places(base,who,olk):
    """olk: a copy of base (a root.olk) with 13 empty places for each of these characters"""
    from olnk import Olnk
    c=Olnk.open(base).child(4);assert c.count>=982
    if os.path.exists(olk+'.new'):os.remove(olk+'.new')
    import shutil;shutil.copyfile(base,olk+'.new')
    with open(olk+'.new','r+b') as g:
        row=c.count;g.seek(0,2);e=(g.tell()+2047)//2048*2048
        # /4's own header has 40 rows to spare, 13 a fighter: for more fighters it grows, over the start of the first entry, which moves to the end
        need=0x20+16*(row+13*len(who));H=max(c.header_size,(need+2047)//2048*2048);D=H-c.header_size
        if D:
            g.seek(c.base);hd=bytearray(g.read(c.header_size))+bytes(D)
            for i in range(row):
                o,z=struct.unpack_from('<II',hd,0x20+16*i)
                if not z:continue
                if o<D:g.seek(c.base+c.header_size+o);d=g.read(z);g.seek(e);g.write(d);o=e-c.base-c.header_size;e=(e+z+2047)//2048*2048
                struct.pack_into('<I',hd,0x20+16*i,o-D)
            struct.pack_into('<I',hd,16,H);g.seek(c.base);g.write(hd)
        for ch in who:
            for o in[0]+list(range(3,15)):
                g.seek(c.base+0x20+16*row);g.write(struct.pack('<IIII',e-c.base-H,SLOT,c.time,0x53570000|ch<<8|o));row+=1;e+=SLOT
        g.truncate(e);assert 0x20+16*row<=H;g.seek(c.base);g.write(struct.pack('<I',row))
    os.replace(olk+'.new',olk)
def root(base,pack,olk):
    """the same from a finished suits.pack: for when Link and Heihachi were built after the suits"""
    with open(pack,'rb') as f:
        h=f.read(24);assert h[:8]==b'SC2SUIT1';n,=struct.unpack_from('<I',h,12);who=[struct.unpack_from('<I',f.read(40),16)[0] for _ in range(n)]
    places(base,who,olk)
if sys.argv[1:2]==['root']:root(*sys.argv[2:5]);sys.exit()
if sys.argv[1:2]==['install'] and len(sys.argv)==3:install(sys.argv[2])
else:sys.exit(__doc__)
