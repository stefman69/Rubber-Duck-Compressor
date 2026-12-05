"""Write the Windows VST3 resource script with explicit names and paths."""
from pathlib import Path

NAMES = (("DUCK.PNG", "PNG", "images/duck.png"),
         ("BATH-TILES.PNG", "PNG", "images/bath-tiles.png"),
         ("SOAP-BUBBLE.PNG", "PNG", "images/soap-bubble.png"),
         ("ROBOTO-REGULAR.TTF", "TTF", "fonts/Roboto-Regular.ttf"))

def write_resource_script(resources):
    resources = Path(resources).resolve()
    lines = ['#pragma code_page(65001)', '// Rubber Duck VST3 native resources']
    for name, kind, relative in NAMES:
        path = resources / relative
        if not path.is_file() or not path.stat().st_size:
            raise RuntimeError('Missing Windows resource: ' + str(path))
        lines.append(f'"{name}" {kind} "{path.as_posix()}"')
    target = resources / 'main.rc'
    target.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    return target
