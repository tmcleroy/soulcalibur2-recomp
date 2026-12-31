#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the DOAXBV swimsuits for Soulcalibur II's fighters from your own two discs. No game data comes with it.

  python3 make_suits.py --xbv DOAXBV.iso --sc2 SoulcaliburII.iso --out FOLDER

  --xbv, --sc2   each a disc image (.iso) or a folder with the disc's files
  --out          where suits.pack and swimsuits-root.olk go (about 3 GB for everything)
  --who NAMES    only these fighters: taki,sophitia,cassandra,mina,xianghua,ivy
  --suits NUMS   only these suits: 25,90,160-165
  --jobs N       how many at a time (default: from this computer's cores and memory)
  --again        make them all again, the finished ones too

Stop it at any time: started again, it goes on where it was. A newer version of this keeps them too. The same discs always give the same files."""
import sys;sys.dont_write_bytecode=True
try:import numpy,PIL
except ImportError:raise SystemExit('make_suits: first do:  python3 -m pip install numpy pillow')
import argparse,collections,concurrent.futures as cf,hashlib,os,shutil,struct,subprocess,sys,tempfile,time
H=getattr(sys,'_MEIPASS',None) or os.path.dirname(os.path.abspath(__file__))
sys.path[:0]=[H]
FROZEN=bool(getattr(sys,'frozen',False))   # (the packed program, package.sh: no Python or compiler on the player's computer)
if sys.argv[1:2]==['--run']:   # one of the maker's own scripts, run by the maker's program itself (also when packed: no Python there)
    import runpy,threading,warnings
    def alone():   # (its input is a pipe only the maker holds: it closes when the maker ends, however it ends)
        try:
            while os.read(0,1):pass
        except OSError:pass
        os._exit(1)
    threading.Thread(target=alone,daemon=True).start();warnings.simplefilter('ignore')
    sys.argv=sys.argv[2:];sys.path[:0]=[os.getcwd()];runpy.run_path(sys.argv[0],run_name='__main__');sys.stdout.flush();sys.exit()
PY=[sys.executable,'--run'] if FROZEN else [sys.executable,os.path.abspath(__file__),'--run']
LIFE,_held=os.pipe()
WHO={'taki':(2,'leifang'),'sophitia':(5,'helena'),'cassandra':(15,'leifang'),'mina':(1,'leifang'),'xianghua':(8,'leifang'),'ivy':(6,'helena')}
LETTER=dict(taki='t',sophitia='so',cassandra='c',mina='m',xianghua='x',ivy='i')
SHAPE='1.22:1,1.30:.95,1.33:.93,1.36:%s,1.39:%s,1.42:.85,1.45:.84,1.48:.90,1.52:1'
def memory():
    """This computer's memory, in GB."""
    try:
        if os.name!='nt':return os.sysconf('SC_PAGE_SIZE')*os.sysconf('SC_PHYS_PAGES')/2**30
        import ctypes
        kb=ctypes.c_ulonglong()
        if ctypes.WinDLL('kernel32').GetPhysicallyInstalledSystemMemory(ctypes.byref(kb)):return kb.value/2**20
    except (ValueError,OSError,AttributeError):pass
    return 8
def behind():
    """Behind whatever else the computer does, and so are the programs this one starts."""
    if os.name!='nt':os.nice(10);return
    import ctypes
    k=ctypes.WinDLL('kernel32');k.GetCurrentProcess.restype=ctypes.c_void_p;k.SetPriorityClass.argtypes=[ctypes.c_void_p,ctypes.c_uint]
    k.SetPriorityClass(k.GetCurrentProcess(),0x4000)   # (below normal)
def fail(t):sys.exit('make_suits: '+t)
SET='1'   # raise it only when suits made before can't share a set with new ones: every player's then start over
def keep_made(tree,now,again):
    """With another version of the maker, all but the finished suits goes; those stay, unless SET was raised or AGAIN."""
    made,mark=tree+'/made',tree+'/version';was=open(mark).read().split() if os.path.exists(mark) else []
    old=was[1] if len(was)>1 else '1'   # (the first ones wrote no set)
    if again or was and old!=SET:
        shutil.rmtree(tree,ignore_errors=True);print('making every suit again')
    elif was and was[0]!=now:
        for f in set(os.listdir(tree))-{'made','version'}:   # (the version is written last: stopped here, this is done over)
            f=os.path.join(tree,f)
            shutil.rmtree(f) if os.path.isdir(f) and not os.path.islink(f) else os.remove(f)
        print('a newer maker: %d finished suits kept'%sum(f.endswith('.vmx') for f in os.listdir(made)) if os.path.isdir(made) else 'a newer maker')
    os.makedirs(made,exist_ok=True);open(mark,'w').write(now+' '+SET)
def disc_files(iso):
    """name -> (place, size) for an Xbox disc image, one whole or only its game part"""
    with open(iso,'rb') as f:
        for base in(0,0x18300000,0xFD90000,0x2080000):
            f.seek(base+0x10000);v=f.read(28)
            if v[:20]==b'MICROSOFT*XBOX*MEDIA':break
        else:fail('%s is not an Xbox disc image'%iso)
        out={}
        def walk(sec,size,path):
            f.seek(base+sec*2048);d=f.read(size);todo=[0];seen=set()
            while todo:
                o=todo.pop()
                if o in seen or o+14>len(d):continue
                seen.add(o);l,r,s,n,a,k=struct.unpack_from('<HHIIBB',d,o)
                if l==0xffff:continue
                name=path+d[o+14:o+14+k].decode('latin-1').lower()
                if a&16:
                    if n:walk(s,n,name+'/')
                else:out[name]=(base+s*2048,n)
                todo+=[x*4 for x in(l,r) if x]
        walk(*struct.unpack_from('<II',v,20),'');return out
def sc2_file(src,work):
    if os.path.isdir(src):
        for n in os.listdir(src):
            if n.lower()=='root.olk':return os.path.join(src,n)
        fail('no root.olk in %s'%src)
    f=disc_files(src);at=f.get('root.olk') or fail('no root.olk on %s: is it Soulcalibur II for Xbox?'%src);to=os.path.join(work,'root.olk')
    if not os.path.exists(to) or os.path.getsize(to)!=at[1]:
        with open(src,'rb') as i,open(to+'.new','wb') as o:
            i.seek(at[0]);n=at[1]
            while n:
                b=i.read(min(n,1<<24)) or fail('%s is cut short'%src);o.write(b);n-=len(b)
        os.replace(to+'.new',to)
    return to
def xbv_reader(src):
    """read(file name, place, length) from the DOAXBV disc, an image or a folder"""
    if os.path.isdir(src):at={n.lower():(os.path.join(src,n),0) for n in os.listdir(src)}
    else:at={n:(src,o) for n,(o,_) in disc_files(src).items()}
    kept={}
    def read(name,o,l):
        if name not in at:fail('no %s on %s: is it Dead or Alive Xtreme Beach Volleyball?'%(name,src))
        f=kept.get(name) or kept.setdefault(name,open(at[name][0],'rb'));f.seek(at[name][1]+o);return f.read(l)
    return read
def digest(names):
    h=hashlib.sha256()
    for n in names:h.update(open(n,'rb').read())
    return h.hexdigest()[:16]
def numbers(t):
    r=set()
    for x in t.split(','):a,_,b=x.partition('-');r|=set(range(int(a),int(b or a)+1))
    return r
STRAPS=os.path.normpath(os.path.join(H,'../../runtime/sc2_straps.c'))   # (the game's own)
def helpers(tree):
    """the two parts written in C: what reads a suit from the disc, and what lays the straps as the game does"""
    if os.path.isdir(os.path.join(H,'bin')):   # (packed: they come made)
        for n in('srt.exe' if os.name=='nt' else 'srt','strap.dylib'):shutil.copy2(os.path.join(H,'bin',n),tree)
        return
    c=os.path.join(H,'c');cc=next((x for x in(os.environ.get('CC'),'cc','clang','gcc') if x and shutil.which(x)),None) or fail('needs a C compiler (macOS: xcode-select --install; Linux: gcc)')
    for o,a in((os.path.join(tree,'srt'),['suit_recipe.c','suit_recipe_tool.c','suit_joints.c','suit_hands.c','suit_legs.c','body_joints.c']),(os.path.join(tree,'strap.dylib'),['-shared','-fPIC',STRAPS])):
        if os.path.exists(o):continue
        p=subprocess.run([cc,'-O2','-o',o+'.new']+a+['-lm'],cwd=c,capture_output=True,text=True)
        if p.returncode:fail('could not compile %s: %s'%(os.path.basename(o),p.stderr[-400:]))
        os.replace(o+'.new',o)
def build(tree,xbv,pack,index,needs,who,nums,env,py):
    """one shape for one fighter in all its colours; gives (number, None or what went wrong)"""
    ch,girl=WHO[who];out=[];memo=tempfile.mkdtemp(dir=os.path.join(tree,'memo'));e=dict(env,CH=str(ch),MEMO=memo,MEMO_HER=os.path.join(tree,'memo',who));k=('.92','.885') if ch!=5 else ('.91','.88')
    e.update(ORIG='1',PLAIN='1',XW='1',WSM='12',SLIM='0',OWN='0.9',SLIMK=SHAPE%k)
    run=lambda a,**x:subprocess.run(a,stdin=LIFE,cwd=tree,env=dict(e,**x),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors='replace')
    try:
        for n in nums:
            tag='_%s%d'%(who,n);d=os.path.join(memo,'%s_%d.dxc'%(girl,n));v='%s/new%d%s.vmx'%(tree,ch,tag);b='%s/b%d%s.pkl'%(tree,ch,tag);made='%s/made/%s_%d'%(tree,who,n);why=None
            try:
                for m in [n]+needs.get((girl,n),[]):
                    f=os.path.join(memo,'%s_%d.dxc'%(girl,m))
                    if not os.path.exists(f):p=run([os.path.join(tree,'srt'),xbv,pack,str(index[girl,m]),f])
                    if not os.path.exists(f):raise RuntimeError('not readable from the DOAXBV disc: '+p.stdout.strip()[-200:])
                p=run(py+['mk.py'],SUIT=os.path.relpath(d[:-4],tree),TAG=tag);open(made+'.log','w').write(p.stdout)
                if p.returncode or not os.path.exists(v):raise RuntimeError(p.stdout.strip().split('\n')[-1][:200])
                p=run(py+['decent.py','%s_%d'%(LETTER[who],n)],B=b)
                if not p.stdout.strip().endswith(' yes'):raise RuntimeError('left out, its cloth does not cover')
                p=run(py+['pic.py',str(ch),made+'.png'],B=b)
                if p.returncode:raise RuntimeError('no picture: '+p.stdout.strip().split('\n')[-1][:200])
                os.replace(v,made+'.vmx')
            except Exception as x:why=str(x)
            for f in(v,b,'%s/fit%s.pkl'%(tree,tag),d):
                if os.path.exists(f):os.remove(f)
            out.append((n,why))
    finally:shutil.rmtree(memo,ignore_errors=True)
    return who,out
def root(base,pack,to):
    """root BASE suits.pack OUT.olk: the game's file made again from a finished pack; BASE a root.olk or a disc image"""
    base,pack,to=map(os.path.abspath,(base,pack,to));t=tempfile.mkdtemp(dir=os.path.dirname(to))
    try:
        with open(base,'rb') as f:f.seek(4);olk=f.read(4)==b'olnk'
        if not olk:base=sc2_file(base,t)
        return subprocess.run(PY+[H+'/swimsuit.py','root',base,pack,to],stdin=LIFE).returncode
    finally:shutil.rmtree(t,ignore_errors=True)
def main():
    if sys.argv[1:2]==['root'] and len(sys.argv)==5:sys.exit(root(*sys.argv[2:]))
    a=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    for n in('--xbv','--sc2','--out'):a.add_argument(n,required=True)
    a.add_argument('--who',default=','.join(WHO));a.add_argument('--suits');a.add_argument('--jobs',type=int);a.add_argument('--base',help='a root.olk to add the places to instead of the disc\'s (the one with Link and Heihachi)');a.add_argument('--again',action='store_true',help='make them all again, the finished ones too');a.add_argument('--tidy',action='store_true',help='delete the working files once everything is made');a=a.parse_args();t0=time.time()
    who=a.who.lower().split(',');bad=[w for w in who if w not in WHO]
    if bad:fail('unknown fighter: '+', '.join(bad))
    for p in(a.xbv,a.sc2):os.path.exists(p) or fail('not found: '+p)
    xbv,out=os.path.abspath(a.xbv),os.path.abspath(a.out);code=sorted(os.path.join(H,f) for f in os.listdir(H) if f.endswith(('.py','.c','.h','.tsv','.list','.gz')));code+=sorted(os.path.join(H,'g',f) for f in os.listdir(H+'/g') if f.endswith('.py'))+sorted(os.path.join(H,'c',f) for f in (os.listdir(H+'/c') if os.path.isdir(H+'/c') else ()))+[p for p in(STRAPS,) if os.path.exists(p)]
    tree=os.path.join(out,'work');keep_made(tree,digest(code),a.again)
    shutil.rmtree(tree+'/memo',ignore_errors=True);[os.makedirs(tree+'/memo/'+w) for w in WHO]
    for f in os.listdir(H):
        if f.endswith(('.py','.tsv')):shutil.copy2(os.path.join(H,f),tree)
    helpers(tree);shutil.copytree(H+'/g',tree+'/g',dirs_exist_ok=True);pack=os.path.join(tree,'suits-v2.pack');z=os.path.join(H,'suits.pack.gz')
    if not os.path.exists(pack):
        import gzip
        import fromdisc
        try:d=fromdisc.restore(gzip.open(z,'rb').read(),open(os.path.join(H,'suits.disc.gz'),'rb').read(),xbv_reader(xbv))
        except (ValueError,OSError):fail('%s is not the DOAXBV disc the suits were worked out from (the American Xbox release)'%xbv)
        with open(pack+'.new','wb') as o:o.write(d)
        os.replace(pack+'.new',pack)
    env=dict(os.environ,SC2_ROOT=sc2_file(a.sc2,tree),OMP_NUM_THREADS='1',OPENBLAS_NUM_THREADS='1',VECLIB_MAXIMUM_THREADS='1',PYTHONDONTWRITEBYTECODE='1',PYTHONUTF8='1')
    if a.base:env['SC2_BASE']=os.path.abspath(a.base)
    index={};group=collections.OrderedDict();needs={}
    for l in open(H+'/suits.tsv',encoding='latin-1').read().split('\n'):
        r=l.split('\t')
        if len(r)>3:index[r[1],int(r[2])]=int(r[0])
    pick=numbers(a.suits) if a.suits else None;sys.path[:0]=[H,H+'/g'];total=0
    for l in open(H+'/suits.list'):
        l=l.split('#')[0].split()
        if not l:continue
        if l[0]=='needs':needs[l[1],int(l[2])]=[int(x) for x in l[3:]];continue
        w,n,shape=l[0],int(l[1]),l[2]
        if w in who and (pick is None or n in pick):
            total+=1
            if not os.path.exists('%s/made/%s_%d.vmx'%(tree,w,n)):group.setdefault((w,shape),[]).append(n)
    todo=sum(map(len,group.values()));cores=os.cpu_count() or 2
    mem=memory()
    jobs=a.jobs or max(1,min(cores//2,int(mem*.4)))   # (half the computer, and behind whatever else it does)
    behind()
    if not total:fail('no such suit for these fighters')
    room=shutil.disk_usage(out).free/1e9;need=1+total*.0045+todo*.0022+jobs*.15
    if room<need:fail('%s needs %.0f GB free, there are %.1f'%(out,need+.5,room))
    print('%d suits, %d to build in %d shapes, %d at a time'%(total,todo,len(group),jobs),flush=True);done=0;wrong=[];t1=time.time()
    with cf.ThreadPoolExecutor(jobs) as ex:
        fs=[ex.submit(build,tree,xbv,pack,index,needs,w,ns,env,PY) for (w,_),ns in sorted(group.items(),key=lambda x:-len(x[1]))]
        try:
            for f in cf.as_completed(fs):
                w,r=f.result();done+=len(r);wrong+=[(w,n,y) for n,y in r if y];print('%4d of %d  %5.0f s  %s %s'%(done,todo,time.time()-t1,w,' '.join(str(n)+('!' if y else '') for n,y in r)),flush=True)
        except KeyboardInterrupt:
            for f in fs:f.cancel()
            print('stopping; start it again to go on');raise SystemExit(1)
    for w,n,y in sorted(wrong):print('not made: %s %d: %s'%(w,n,y))
    if not any(f.endswith('.vmx') for f in os.listdir(tree+'/made')):fail('nothing was made')
    keep=set(who);p=subprocess.run(PY+['swimsuit.py','install',out],stdin=LIFE,cwd=tree,env=env);shutil.rmtree(tree+'/memo',ignore_errors=True)
    if p.returncode:fail('could not write suits.pack')
    if a.tidy and not wrong:shutil.rmtree(tree)
    print('done in %.0f minutes'%((time.time()-t0)/60));sys.exit(1 if wrong else 0)
if __name__=='__main__':main()
