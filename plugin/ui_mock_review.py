#!/usr/bin/env python3
"""Partial-source UI contract review, NOT a native graphics or asset test."""
import argparse, os, subprocess, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cxx', default=os.environ.get('CXX', 'g++'))
    args = parser.parse_args()
    # The mock graphics adapter never decodes images. Only the duck aspect
    # ratio is used in the actual Editor.h code. Dimensions verified against
    # the IHDR of the original R029 PNG (blob 3a4e40b6616cb08e81ea537f0cd7c1a25568dd0d).
    # Keep substitutes strictly outside the production source tree.
    with tempfile.TemporaryDirectory(prefix='rubber-duck-ui-mock-') as d:
        work = Path(d)
        (work/'DuckAsset.h').write_text('#pragma once\nnamespace mb4ui {inline constexpr int duckWidth=112,duckHeight=106;}\n', encoding='utf-8')
        (work/'BathArt.h').write_text('#pragma once\n', encoding='utf-8')
        exe = work/('ui_contract.exe' if os.name == 'nt' else 'ui_contract')
        subprocess.run([args.cxx, '-O2', '-std=c++17', '-pthread', '-I'+str(work), str(ROOT/'Tests/ui_contract.cpp'), '-o', str(exe)], check=True)
        env = dict(os.environ, XDG_CONFIG_HOME=str(work/'prefs'), APPDATA=str(work/'prefs'), LOCALAPPDATA=str(work/'prefs'), HOME=str(work/'home'))
        subprocess.run([str(exe)], check=True, env=env, cwd=work)
    print('PASS mock-host UI contract only; native assets / VST3 not tested')

if __name__ == '__main__':
    main()
