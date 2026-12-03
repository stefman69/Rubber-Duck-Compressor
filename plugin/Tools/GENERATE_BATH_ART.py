#!/usr/bin/env python3
"""Optional development-only art generator (Pillow + NumPy). No photo pixels used.
The checked-in PNGs and header mean no art dependencies are needed to build.
"""
from pathlib import Path
from PIL import Image
import numpy as np
root=Path(__file__).resolve().parent.parent
rng=np.random.default_rng(1502)
w,h=520,378
# Small square glazed ceramic tiles; reference-inspired muted olive/sage/eucalyptus.
canvas=np.full((h,w,3),[211,219,202],dtype=np.uint8)
palette=np.array([[101,127,105],[117,146,128],[142,161,134],[83,119,109],[131,151,119],[157,174,150],[102,138,124],[119,139,106],[149,166,144]])
for y in range(0,h,15):
 for x in range(0,w,15):
  tw=min(14,w-x); th=min(14,h-y)
  Y,X=np.mgrid[:th,:tw]; u=X/13; v=Y/13
  base=palette[rng.integers(len(palette))].astype(float)
  # Smooth glaze mottling, broad reflective streak, darker ceramic edges.
  f=rng.uniform(0,6.28,3)
  noise=3.0*np.sin(u*5+v*4+f[0])+2.4*np.cos(v*11+f[1])+2*np.sin(u*13+v*5+f[2])
  glaze=10*np.exp(-((u-rng.uniform(.22,.65))/.18)**2)*(0.65+0.35*np.cos(v*4+f[2]))
  edge=np.where((X==0)|(Y==0),9,np.where((X==13)|(Y==13),-9,0))
  rgb=base[None,None,:]+(noise+glaze+edge)[:,:,None]
  canvas[y:y+th,x:x+tw]=np.clip(rgb,0,255).astype(np.uint8)
Image.fromarray(canvas).save(root/'Assets/bath-tiles.png',optimize=True)
# Transparent soap film, interference colors and specular highlights.
n=96; Y,X=np.mgrid[:n,:n]; x=(X-(n-1)/2)/(n*.43); y=(Y-(n-1)/2)/(n*.43)
r=np.sqrt(x*x+y*y); a=np.arctan2(y,x); edge=np.clip((1-r)*n*.43,0,1)
rim=np.exp(-((r-.91)/.085)**2); inner=np.exp(-((r-.72)/.13)**2)
colors=np.stack([.5+.5*np.cos(a+2.8*r),.5+.5*np.cos(a+2.8*r-2.1),.5+.5*np.cos(a+2.8*r+2.1)],axis=-1)
film=np.array([113,169,201])+colors*np.array([122,76,51]); rgb=film.copy()
# Deep teal lower rim for visibility on pale backgrounds, white highlight upper left.
shadow=rim*np.clip(y+.35,0,1)*.55
rgb=rgb*(1-shadow[:,:,None])+np.array([44,121,143])*shadow[:,:,None]
shine=np.exp(-((x+.38)/.25)**2-((y+.48)/.11)**2)*.95+np.exp(-((x+.49)/.11)**2-((y+.26)/.18)**2)*.82
shine=np.clip(shine,0,1); rgb=rgb*(1-shine[:,:,None])+255*shine[:,:,None]
alpha=edge*np.clip(.035+.77*rim+.16*inner+.9*shine,0,1)
rgba=np.concatenate([np.clip(rgb,0,255),alpha[:,:,None]*255],axis=-1).astype(np.uint8)
Image.fromarray(rgba).resize((64,64),Image.Resampling.LANCZOS).save(root/'Assets/soap-bubble.png',optimize=True)
