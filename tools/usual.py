#!/usr/bin/env python3
# usual.py <image.bin> <trace.bin>...: calls through a pointer that nearly always come to
# the same function, from recorded play, as lines for tools/lift/usual.h. A place has to do so in every recording it is in.
import sys, struct, collections
d = open(sys.argv[1], 'rb').read()   # the game's memory with every module in its place (LIFT_IMAGE)
def word(a): return struct.unpack_from('>I', d, a - 0x80000000)[0] if 0x80000000 <= a < 0x80000000 + len(d) else 0
memo = {}
def call(b):     # the jump through ctr that ends the piece, or 0
    if b not in memo:
        a = b; r = 0
        for _ in range(400):
            w = word(a); h = w >> 26
            if w == 0x4E800421: r = a; break
            if not w or h in (16, 18) or w in (0x4E800020, 0x4E800420): break
            a += 4
        memo[b] = r
    return memo[b]
every = collections.defaultdict(list); pieces = 0
for f in sys.argv[2:]:
    t = open(f, 'rb').read(); n = len(t) // 4; t = struct.unpack('>%dI' % n, t); at = t[0] // 4 % (n - 1); t = t[1:]; t = t[at:] + t[:at]
    b = [x | 0x80000000 for x in t if x and not x >> 30]; pieces += len(b); c = collections.defaultdict(collections.Counter)
    for k in range(len(b) - 1):
        w = call(b[k])
        if w: c[w][b[k + 1]] += 1
    for w in c: every[w].append(c[w])
good = []; total = sum(sum(sum(c.values()) for c in v) for v in every.values())
for w, v in every.items():
    s = sum(v, collections.Counter()); to, n = s.most_common(1)[0]; all_ = sum(s.values())
    if all(c[to] >= .85 * sum(c.values()) for c in v) and all_ >= 12 * len(sys.argv[2:]): good.append((n, all_, w, to, len(v)))
good.sort(reverse=True); print('// %d calls through pointers in %d pieces; %d of them at these %d places' % (total, pieces, sum(g[1] for g in good), len(good)))
for n, a, w, to, v in good: print('{0x%08X, 0x%08X},  // %d of %d, in %d recordings' % (w, to, n, a, v))
