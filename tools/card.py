#!/usr/bin/env python3
# card.py <picture> <out>: a picture for a version's card in the start menu (menu.cpp): cut to 2:3 from its middle, 352 x 528, round corners,
# as a texture of the game's kind (8 bits each, tiles of 4 x 4). Needs a Mac's sips
import struct, subprocess, sys, tempfile, os
W, H, R = 352, 528, 26
src, out = sys.argv[1:3]
def size(p):
    o = subprocess.run(['sips', '-g', 'pixelWidth', '-g', 'pixelHeight', p], capture_output=True, text=True, check=True).stdout.split()
    return int(o[o.index('pixelWidth:') + 1]), int(o[o.index('pixelHeight:') + 1])
with tempfile.TemporaryDirectory() as d:
    t = os.path.join(d, 't.bmp'); w, h = size(src)
    if w * H > h * W: cw, ch = h * W // H, h
    else: cw, ch = w, w * H // W
    subprocess.run(['sips', '-c', str(ch), str(cw), src, '-s', 'format', 'bmp', '--out', t], capture_output=True, check=True)
    subprocess.run(['sips', '-z', str(H), str(W), t], capture_output=True, check=True)
    b = open(t, 'rb').read()
off, = struct.unpack_from('<I', b, 10); w, h, _, bits = struct.unpack_from('<iiHH', b, 18)
assert w == W and abs(h) == H and bits in (24, 32), (w, h, bits)
row = (W * bits // 8 + 3) & ~3; n = bits // 8
def dot(x, y):
    p = off + (y if h < 0 else H - 1 - y) * row + x * n
    dx = max(R - x - .5, x + .5 - (W - R), 0); dy = max(R - y - .5, y + .5 - (H - R), 0)
    a = 255 if not (dx and dy) else int(255 * min(1, max(0, R + .5 - (dx * dx + dy * dy) ** .5)))
    return a, b[p + 2], b[p + 1], b[p]
o = bytearray()
for ty in range(0, H, 4):
    for tx in range(0, W, 4):
        q = [dot(tx + x, ty + y) for y in range(4) for x in range(4)]
        for a, r, g, c in q: o += bytes((a, r))
        for a, r, g, c in q: o += bytes((g, c))
open(out, 'wb').write(o)
