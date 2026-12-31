#!/usr/bin/env python3
"""pack_sums.py <the pack's folder, as it goes on an SD card> > <list>: "path|size|check number" for every file the game reads, for
ps3/src/import.cpp. The first line is the one a USB drive is searched for."""
import os, sys
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from disc_sums_check import check
SKIP = ('Source', 'GCTRealMate', 'launcher')
def wanted(top):
    root = os.path.dirname(os.path.abspath(top)); out = []
    for d, folders, files in os.walk(os.path.abspath(top)):
        if d == os.path.abspath(top): folders[:] = [f for f in folders if f not in SKIP]
        folders.sort(); out += [os.path.join(d, f) for f in sorted(files) if not f.startswith('.') and (d != os.path.abspath(top) or f.endswith(('.GCT', '.xml')))]
    out.sort(key=lambda p: not p.endswith('.GCT')); return root, out
if __name__ == '__main__':
    root, files = wanted(sys.argv[1])
    with Pool(4) as pool: sums = pool.map(check, files, 8)
    for p, s in zip(files, sums): print(f'{p[len(root):]}|{os.path.getsize(p)}|{s:08x}')
