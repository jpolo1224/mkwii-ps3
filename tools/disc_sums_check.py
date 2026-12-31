"""The check number of a file; ps3/src/import.cpp has the same."""
import struct
def check(p):  # import.cpp has the same
    h = 0xCBF29CE484222325; M = (1 << 64) - 1
    with open(p, 'rb') as f:
        while True:
            b = f.read(1 << 20)
            if not b: break
            b += bytes(-len(b) % 8)
            for w in struct.unpack('>%dQ' % (len(b) // 8), b): h = ((h ^ w) * 0x100000001B3) & M
    return (h >> 32 ^ h) & 0xFFFFFFFF
