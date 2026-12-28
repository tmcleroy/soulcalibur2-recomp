# SPDX-License-Identifier: GPL-3.0-or-later
"""pic.py FIGHTER OUT.png: the view the game's suit picker shows (the second of the four in the maker's own pictures)"""
import os,sys;c,o=sys.argv[1:3];os.environ['CH']=c;sys.path[:0]=[os.getcwd(),os.getcwd()+'/g']
from pose import *
import pickle;from PIL import Image
b=pickle.load(open(os.environ['B'],'rb'));im=Image.new('RGB',(2400,1200));im.paste(render(b[1]+b[2],40,W=600,H=1200,center=(0,1.14,0),height=1.2),(600,0));im.save(o)
