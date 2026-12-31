#!/usr/bin/env python3
"""modules.py <disc folder> <tables.bin> <image.bin (LIFT_IMAGE)>: links all of the disc's modules a second time, plainly and
without our loader's code, and compares: every byte, every branch, and whether there is converted code where they point."""
import sys, os, struct, glob
disc, tables, image = sys.argv[1:4]
t = open(tables, 'rb').read(); W = struct.unpack('>%dI' % (len(t) // 4), t[:len(t) // 4 * 4]); im = open(image, 'rb').read()
hles, traps, places = W[:3]; at = 3 + hles + 2 * traps; place = set(W[at:at + 2 * places:2]); at += 2 * places; slots = W[at]; at += 1 + slots
n = W[at]; at += 1; mods = {}
for _ in range(n):
    r = W[at:at + 39]; at += 39; name = struct.pack('>7I', *r[:7]).split(b'\0')[0].decode()
    mods[r[7]] = dict(name=name, image=r[8], bss=r[9], bss_size=r[10], fixed=r[11], sections=r[13], at=r[14:38], stays=r[38])
files = {}
for p in glob.glob(disc + '/files/module/*.rel'):
    b = open(p, 'rb').read(); files[struct.unpack_from('>I', b)[0]] = (os.path.basename(p), b)
print(len(files), 'files,', len(mods), 'modules in the program,', len(set(files) ^ set(mods)), 'only in one'); wrong = {}; count = dict(bytes=0, relocations=0, branches=0, far=0, code=0)
def bad(k, *a):
    wrong[k] = wrong.get(k, 0) + 1
    if wrong[k] <= 4: print('  ', k, *a)
spans = sorted((m['image'], max(m['image'] + m['fixed'], m['bss'] + m['bss_size']), m['name']) for m in mods.values())
for a, b in zip(spans, spans[1:]):
    if a[1] > b[0]: bad('two in one place', a, b)
BASE = 0x80000000; mem = bytearray(im); code = []
for i, (name, f) in files.items():
    m = mods[i]; w = lambda o: struct.unpack_from('>I', f, o)[0]; tab = w(16); sec = [0] * w(12)
    for k in range(1, len(sec)):
        o, s = w(tab + 8 * k), w(tab + 8 * k + 4)
        if s:
            sec[k] = m['image'] + (o & ~1) if o & ~1 else m['bss']
            if o & 1: code.append((sec[k], sec[k] + s, i))
            if (m['at'][k] & ~1) != sec[k]: bad('a section elsewhere', name, k)
    m['sec'] = sec; m['entry'] = [(f[0x30 + k], w(0x34 + 4 * k)) for k in range(3)]
    mem[m['image'] - BASE:m['image'] - BASE + m['fixed']] = f[:m['fixed']]
    mem[m['bss'] - BASE:m['bss'] - BASE + m['bss_size']] = bytes(m['bss_size'])
for a, b in ((0x800064E0 - 0x24E0, 0x800064E0), (0x8000C860, 0x804064E0)): code.append((a, b, 0))
code.sort(); import bisect; begins = [c[0] for c in code]
def in_code(a): k = bisect.bisect(begins, a) - 1; return k >= 0 and a < code[k][1]
for i, (name, f) in files.items():
    m = mods[i]; w = lambda o: struct.unpack_from('>I', f, o)[0]
    for k in range(0, w(0x2C), 8):
        other, p = w(w(0x28) + k), w(w(0x28) + k + 4); here = 0
        if other and other not in files: bad('needs an unknown module', name, other); continue
        while True:
            off, kind, s, add = struct.unpack_from('>HBBI', f, p); p += 8; here += off
            if kind == 203: break
            if kind == 202: here = m['sec'][s]; continue
            if kind in (0, 201): continue
            to = add + (mods[other]['sec'][s] if other else 0); q = here - BASE; count['relocations'] += 1
            if other and not mods[other]['sec'][s]: bad('to an empty section', name, '%08X' % here)
            if kind == 1: struct.pack_into('>I', mem, q, to)
            elif kind == 4: struct.pack_into('>H', mem, q, to & 0xFFFF)
            elif kind == 5: struct.pack_into('>H', mem, q, to >> 16)
            elif kind == 6: struct.pack_into('>H', mem, q, (to + 0x8000) >> 16 & 0xFFFF)
            elif kind == 10:
                struct.pack_into('>I', mem, q, struct.unpack_from('>I', mem, q)[0] & 0xFC000003 | (to - here) & 0x3FFFFFC); count['branches'] += 1
                x = struct.unpack_from('>I', im, q)[0]; d = x & 0x3FFFFFC; d -= 0x4000000 if d & 0x2000000 else 0; g = here + d  # ours, as the program reads it
                if g < BASE: g += 0x4000000
                elif g >= 0x82800000: g -= 0x4000000
                count['far'] += not -0x2000000 <= to - here < 0x2000000
                if g != to: bad('a branch elsewhere', name, '%08X to %08X, ours %08X' % (here, to, g))
            else: bad('unknown kind', kind)
            if kind in (1, 10) and in_code(to):
                count['code'] += 1
                if kind == 1 and to not in place: bad('no converted code there', name, '%08X points to %08X' % (here, to))
for i, (name, f) in files.items():
    m = mods[i]
    for a, s in ((m['image'], m['fixed']), (m['bss'], m['bss_size'])):
        count['bytes'] += s; x, y = mem[a - BASE:a - BASE + s], im[a - BASE:a - BASE + s]
        if x != y: k = next(k for k in range(s) if x[k] != y[k]); bad('bytes differ', name, '%08X' % (a + k))
    for s, o in m['entry']:
        if s and m['sec'][s] + o not in place: bad('its beginning or end is no place', name, '%08X' % (m['sec'][s] + o))
print(count); print('wrong:', wrong or 'nothing'); sys.exit(bool(wrong))
