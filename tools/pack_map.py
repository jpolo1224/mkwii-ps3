#!/usr/bin/env python3
"""pack_map.py <disc's fst.bin> <folder that stands for the SD card> <the pack's .xml in it> <section> <option> <choice's number> <out>
Which of a pack's files takes the place of which of the disc's, as Riivolution would do it: lines "path on the disc|path in the pack|size"."""
import os, struct, sys, xml.etree.ElementTree as X
def tree(path):  # the disc's files, by their path in small letters
    d = open(path, 'rb').read(); n = struct.unpack_from('>I', d, 8)[0]; out, at = {}, [(n, '')]
    for i in range(1, n):
        while len(at) > 1 and i >= at[-1][0]: at.pop()
        w, _, size = struct.unpack_from('>III', d, 12 * i); o = 12 * n + (w & 0xFFFFFF); p = at[-1][1] + '/' + d[o:d.index(b'\0', o)].decode('latin-1')
        if w >> 24: at.append((size, p))
        else: out[p.lower()] = p
    return out
def main(fst, sd, xml, section, option, choice, to):
    disc = tree(fst); names = {}
    for p in disc.values(): names.setdefault(p.rsplit('/', 1)[1].lower(), []).append(p)
    root = X.parse(os.path.join(sd, xml)).getroot(); got, params, missing = {}, {}, []
    yes = lambda e, k, d: (e.get(k) or d).lower() in ('true', 'yes', '1')
    def find(path):  # whatever its letters' size, as on an SD card
        at = sd
        for part in path.replace('\\', '/').split('/'):
            if part in ('', '.'): continue
            if part == '..': raise SystemExit('a path that leads out of the pack: ' + path)
            if not os.path.isdir(at): return None
            hit = [e for e in os.listdir(at) if e.lower() == part.lower()]
            if not hit: return None
            at = os.path.join(at, part if part in hit else hit[0])
        return at
    def take(where, host, create):
        old = disc.get(where.lower())
        if old or create: got[where.lower()] = (old or where, host)
    ids = []
    for s in root.iter('section'):
        if s.get('name').lower() != section.lower(): continue
        for o in s.iter('option'):
            if o.get('name').lower() != option.lower(): continue
            c = o.findall('choice')[int(choice) - 1]
            for e in o.findall('param') + c.findall('param'): params[e.get('name')] = e.get('value')
            for e in c.findall('patch'): ids.append((e.get('id'), {**params, **{q.get('name'): q.get('value') for q in e.findall('param')}}))
    if not ids: raise SystemExit('no such choice')
    top = root.get('root') or ''
    for id_, par in ids:
        def f(s):
            for k, v in (('__gameid', 'RMC'), ('__region', 'E'), ('__maker', '01')): s = s.replace('{$%s}' % k, v)
            for k, v in par.items(): s = s.replace('{$%s}' % k, v or '')
            return s
        for p in root.findall('patch'):
            if p.get('id') != id_: continue
            base = f(p.get('root') or top); full = lambda s: s if s.startswith('/') else base + '/' + s
            for e in sorted(p, key=lambda e: e.tag == 'folder'):  # single files first, as Dolphin does it: a folder's stand before them
                if e.tag not in ('file', 'folder', 'memory', 'savegame', 'shift'): print('not known:', e.tag)
                if e.tag == 'shift': raise SystemExit('shifts are not made')
                if e.tag in ('memory', 'savegame'): print(e.tag, {k: v for k, v in e.attrib.items()})
                if e.tag not in ('file', 'folder'): continue
                ext, where = full(f(e.get('external'))), f(e.get('disc') or ''); h = find(ext)
                if e.get('offset') or e.get('length') or e.get('fileoffset'): raise SystemExit('a part of a file: ' + ext)
                if h is None: missing.append(ext); continue
                if e.tag == 'file':
                    for w in ([where] if where.startswith('/') else names.get(where.lower(), [])): take(w, h, yes(e, 'create', 'false'))
                    continue
                for d, dirs, files in os.walk(h):
                    dirs.sort()
                    if not yes(e, 'recursive', 'true'): dirs.clear()
                    for n in sorted(files):
                        if n.startswith('.'): continue
                        inside = os.path.relpath(os.path.join(d, n), h).replace(os.sep, '/')
                        if where: take('/' + (where.strip('/') + '/' + inside).strip('/'), os.path.join(d, n), yes(e, 'create', 'false'))
                        else:
                            for w in names.get(n.lower(), []): take(w, os.path.join(d, n), False)
    with open(to, 'w', encoding='utf-8') as o:
        for k in sorted(got): w, h = got[k]; o.write('%s|/%s|%d\n' % (w, os.path.relpath(h, sd), os.path.getsize(h)))
    print(len(got), 'files,', sum(k in disc for k in got), "in the place of one of the disc's,", sum(os.path.getsize(h) for _, h in got.values()), 'bytes')
    for m in missing: print('not in the pack:', m)
main(*sys.argv[1:])
