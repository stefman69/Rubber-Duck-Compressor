"""Add a distinct middle-button modifier to this revision's own iPlug2 checkout.
Windows mouse capture must include middle movement and release, not just down.
The edits are guarded and idempotent; never touch another checkout.
"""
from pathlib import Path
import re

def patch_text(header, source):
    marker='// Rubber Duck middle-button modifier'
    if marker not in header:
        header,n=re.subn(r'(struct IMouseMod\s*\{\s*bool L, R, S, C, A;)',r'\1\n  bool M = false; '+marker,header,count=1)
        if n!=1: raise RuntimeError('Cannot locate iPlug2 IMouseMod; update middle-button adapter')
    # GetMouseInfo is the canonical path used by down, drag and up.
    if 'info.ms.M = (wParam & MK_MBUTTON) != 0;' not in source:
        a=source.index('IGraphicsWin::GetMouseInfo(');b=source.index('return info;',a)
        source=source[:b]+'info.ms.M = (wParam & MK_MBUTTON) != 0;\n  '+source[b:]
    for action in ('DOWN','UP'):
        pat=r'(case WM_LBUTTON'+action+r':\s*case WM_RBUTTON'+action+r':|case WM_RBUTTON'+action+r':\s*case WM_LBUTTON'+action+r':)(\s*)(case WM_MBUTTON'+action+r':)?'
        def add(m): return m.group(1)+'\n    case WM_MBUTTON'+action+':'+m.group(2) if not m.group(3) else m.group(0)
        source,n=re.subn(pat,add,source,count=1)
        if n!=1: raise RuntimeError('Cannot find iPlug2 mouse '+action+' dispatch')
    # The mouse move handler currently treats middle-only as hover.
    a=source.index('case WM_MOUSEMOVE:');b=source.index('case WM_MOUSEHOVER:',a)
    block=source[a:b]
    if 'MK_LBUTTON | MK_RBUTTON | MK_MBUTTON' not in block:
        block,n=re.subn(r'MK_LBUTTON\s*\|\s*MK_RBUTTON', 'MK_LBUTTON | MK_RBUTTON | MK_MBUTTON',block,count=1)
        if n!=1: raise RuntimeError('Cannot find iPlug2 mouse capture mask')
        source=source[:a]+block+source[b:]
    return header,source

def patch_checkout(root):
    root=Path(root)
    h=root/'IGraphics'/'IGraphicsStructs.h';p=root/'IGraphics'/'Platforms'/'IGraphicsWin.cpp'
    original=(h.read_text(encoding='utf-8-sig'),p.read_text(encoding='utf-8-sig'))
    result=patch_text(*original)
    for path,old,new in zip((h,p),original,result):
        if old!=new:path.write_text(new,encoding='utf-8')
    print('PASS Windows middle-button down / capture / drag / release adapter',flush=True)

if __name__=='__main__':
    import sys
    patch_checkout(sys.argv[1])
