#!/usr/bin/env python3
"""Verify the authored distribution bytes, before editing or building."""
from pathlib import Path
import hashlib, sys
root=Path(__file__).resolve().parent
manifest=root/'SOURCE_SHA256SUMS.txt'
errors=[]; count=0
for line in manifest.read_text(encoding='utf-8').splitlines():
    expected, name=line.split('  ',1)
    file=(root/name).resolve()
    if root not in file.parents or not file.is_file():
        errors.append('missing/invalid '+name); continue
    actual=hashlib.sha256(file.read_bytes()).hexdigest()
    if actual!=expected: errors.append('hash mismatch '+name)
    count+=1
for err in errors: print(err)
if errors: sys.exit(1)
print(f'PASS distribution manifest ({count} files)')
