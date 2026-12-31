#!/usr/bin/env python3
"""profile.py <ways.bin> <folder>: the .gcda files for PROFILE=<folder> tools/build.sh from what the counting program wrote"""
import os, struct, sys
d = open(sys.argv[1], 'rb').read(); i = 0; name = None; files = {}
while i < len(d):
    k = d[i:i + 1]; n = struct.unpack_from('>I', d, i + 1)[0]; v = d[i + 5:i + 5 + n]; i += 5 + n
    if k == b'F': name = os.path.basename(v.decode()); files[name] = b''
    elif k == b'D': files[name] += v
    else: sys.exit('not whole')
# The program does not write its summary, and without one gcc takes nothing for rare: how many runs (as if each hundred thousandth of the most
# made one: what ran less often than that by far is rare), and the highest count of all, against which it judges what is hot.
def counts(v):
    i = 16
    while i + 8 <= len(v):
        tag, n = struct.unpack_from('>Ii', v, i); i += 8
        if tag == 0x01A10000 and n > 0: yield from (lo | hi << 32 for lo, hi in struct.iter_unpack('>II', v[i:i + n]))
        i += max(n, 0)
top = max(max(counts(v), default=0) for v in files.values()); runs = max(1, top // 100000)
for n, v in files.items(): files[n] = v[:16] + struct.pack('>IIII', 0xA1000000, 8, runs, min(top, 0x7FFFFFFF)) + v[16:]
os.makedirs(sys.argv[2], exist_ok=True)
for n, v in files.items(): open(os.path.join(sys.argv[2], n), 'wb').write(v)
print('the highest count', top, 'and', runs, 'runs;', len(files), 'files,', sum(map(len, files.values())), 'bytes; for example', sorted(files)[0])
