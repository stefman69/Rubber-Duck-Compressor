"""Prepare a correctly named VST3 bundle; deploy only after native validation."""
from pathlib import Path
import shutil, time, struct
NAMES=('duck.png','bath-tiles.png','soap-bubble.png')

def stage_bundle(raw, output, images, font, framework):
    source=raw/'Contents'/'x86_64-win'/'RubberDuck.vst3'
    if not source.is_file(): raise RuntimeError('Missing actual x64 binary: '+str(source))
    data=source.read_bytes()
    if len(data)<64 or data[:2]!=b'MZ': raise RuntimeError('Not a Windows PE binary')
    offset=struct.unpack_from('<I',data,60)[0]
    if data[offset:offset+6]!=b'PE\0\0\x64\x86': raise RuntimeError('Expected x64 Windows binary')
    if output.exists():shutil.rmtree(output)
    output.parent.mkdir(parents=True,exist_ok=True)
    shutil.copytree(raw,output)
    binary=output/'Contents'/'x86_64-win'/'Rubber Duck.vst3'
    (binary.parent/'RubberDuck.vst3').rename(binary)
    res=output/'Contents'/'Resources'
    (res/'images').mkdir(parents=True,exist_ok=True)
    (res/'fonts').mkdir(parents=True,exist_ok=True)
    for name in NAMES:
        content=(images/name).read_bytes()
        if not content.startswith(b'\x89PNG\r\n\x1a\n'): raise RuntimeError('Invalid PNG: '+name)
        shutil.copy2(images/name,res/'images'/name)
    if not font.is_file() or not font.stat().st_size: raise RuntimeError('Missing font resource')
    shutil.copy2(font,res/'fonts'/font.name)
    for name in ('LICENSE.txt','LICENSE','LICENSE.md'):
        f=framework/name
        if f.is_file():shutil.copy2(f,res/'iPlug2-LICENSE.txt');break
    return binary

def install_bundle(bundle, dest, backup):
    dest.mkdir(parents=True,exist_ok=True);backup.mkdir(parents=True,exist_ok=True)
    final=dest/bundle.name; tmp=dest/('Rubber Duck.installing-'+str(time.time_ns()))
    shutil.copytree(bundle,tmp)
    saved=[]
    try:
        for name in ('Rubber Duck.vst3','RubberDuck.vst3','MB4Dynamics.vst3'):
            old=dest/name
            if old.exists():
                b=backup/(str(time.time_ns())+'-'+name);shutil.move(str(old),str(b));saved.append((old,b))
        tmp.rename(final)
    except BaseException:
        for old,b in reversed(saved):
            if not old.exists():shutil.move(str(b),str(old))
        if tmp.exists():shutil.rmtree(tmp)
        raise
    return final,[b for _,b in saved]
