# SPDX-License-Identifier: GPL-3.0-or-later
"""Finished suits stay when the maker changes, and go only when they must (make_suits.py keep_made). No discs needed."""
import os,sys,tempfile,types
for n in('numpy','PIL'):sys.modules.setdefault(n,types.ModuleType(n))
sys.path[:0]=[os.path.join(os.path.dirname(os.path.abspath(__file__)),'suits')]
import make_suits as m
def put(p,t=''):
    os.makedirs(os.path.dirname(p),exist_ok=True);open(p,'w').write(t)
def tree(root,version):
    t=os.path.join(root,'work');put(t+'/made/taki_25.vmx','suit');put(t+'/made/taki_25.png');put(t+'/srt');put(t+'/g/a.py');put(t+'/memo/taki/x')
    if version:put(t+'/version',version)
    return t
def look(t):return sorted(os.listdir(t)),os.path.exists(t+'/made/taki_25.vmx')
ALL=['g','made','memo','srt','version'];BARE=['made','version']
for what,version,again,want in(
    ('the same maker goes on','new 1',False,(ALL,True)),
    ('another maker keeps the finished suits','old 1',False,(BARE,True)),
    ('so does one from before the set was written','old',False,(BARE,True)),
    ('another set starts over','old 0',False,(BARE,False)),
    ('--again starts over','new 1',True,(BARE,False))):
    with tempfile.TemporaryDirectory() as root:
        t=tree(root,version);m.keep_made(t,'new',again);got=look(t)
        assert got==want and open(t+'/version').read()=='new '+m.SET,(what,got)
        print('ok:',what)
with tempfile.TemporaryDirectory() as root:
    t=os.path.join(root,'out','work');m.keep_made(t,'new',False);assert sorted(os.listdir(t))==BARE;print('ok: a first build')
