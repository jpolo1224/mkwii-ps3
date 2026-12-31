// stream <folder with stream.bin, mem1.bin, mem2.bin>: what the graphics commands of the last pictures consist of (debug/trace.txt writes them):
// how many of each, what follows what, and how many write a value that is there already.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace std; using u8 = uint8_t; using u32 = uint32_t;
static vector<u8> file(string n) { vector<u8> v; FILE* f = fopen(n.c_str(), "rb"); if (!f) { perror(n.c_str()); exit(1); } fseek(f, 0, SEEK_END); v.resize(ftell(f)); rewind(f); if (fread(v.data(), 1, v.size(), f) != v.size()) exit(1); fclose(f); return v; }
static u32 be(const u8* p) { return u32(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; } static u32 h(const u8* p) { return p[0] << 8 | p[1]; }
static u32 bits(u32 v, unsigned l, unsigned n) { return v >> l & ((1u << n) - 1); }
static vector<u8> m1, m2; static u32 cp[256], bp[256], xf[0x1100], tev[2][8]; static bool counting, dry; static size_t pictures, unknown;
struct N { size_t all = 0, same = 0; }; static map<string, N> kinds; static map<u32, N> bps, cps, xfs, xf1; static map<string, size_t> pairs; static size_t zeros, zeroRuns, lists, listBytes; static string lastk;
static void one(const string& k, bool same = false) { if (!counting) return; kinds[k].all++; kinds[k].same += same; pairs[lastk + ">" + k]++; lastk = k; }
static u32 part(u32 f) { return f < 2 ? 1 : f < 4 ? 2 : 4; } static u32 stored(u32 t, u32 d) { return t == 1 ? d : t == 2 ? 1 : t == 3 ? 2 : 0; }
static u32 size(unsigned v) { const u32 lo = cp[0x50], hi = cp[0x60], a = cp[0x70 + v], b = cp[0x80 + v], c = cp[0x90 + v]; static const u8 col[8] = {2, 3, 4, 2, 3, 4, 0, 0}, el[8] = {21, 0, 9, 18, 27, 5, 14, 23}, fm[8] = {22, 1, 10, 19, 28, 6, 15, 24};
    u32 n = 0; for (int i = 0; i < 9; i++) n += bits(lo, i, 1); n += stored(bits(lo, 9, 2), (bits(a, 0, 1) ? 3 : 2) * part(bits(a, 1, 3)));
    const u32 vec = bits(a, 9, 1) ? 3 : 1, t = bits(lo, 11, 2); u32 nr = stored(t, 3 * vec * part(bits(a, 10, 3))); if (bits(a, 31, 1) && vec == 3 && t >= 2) nr *= 3;
    n += nr + stored(bits(lo, 13, 2), col[bits(a, 14, 3)]) + stored(bits(lo, 15, 2), col[bits(a, 18, 3)]); const u32 g[8] = {a, b, b, b, b, c, c, c};
    for (int i = 0; i < 8; i++) n += stored(bits(hi, 2 * i, 2), (bits(g[i], el[i], 1) ? 2 : 1) * part(bits(g[i], fm[i], 3))); return n; }
static const u8* at(u32 a, u32 n) { a &= 0x3FFFFFFF; if (a + n <= m1.size()) return &m1[a]; if (a >= 0x10000000 && a - 0x10000000 + n <= m2.size()) return &m2[a - 0x10000000]; return nullptr; }
static size_t run(const u8* p, size_t n, bool list) {
    const u8 *s = p, *e = p + n;
    while (p < e) { const u8 o = *p; const size_t have = e - p;
        if (o >= 0x80 && o < 0xC0) { if (have < 3) break; const u32 z = size(o & 7); const size_t t = 3 + size_t(h(p + 1)) * z; if (have < t) { if (list) unknown++; break; } one(list ? "draw (list)" : "draw"); p += t; continue; }
        switch (o) {
        case 0: { size_t k = 0; while (p < e && !*p) { p++; k++; } if (counting) { zeros += k; zeroRuns++; } one("0"); continue; }
        case 0x44: case 0x48: p++; one("cache"); continue;
        case 8: { if (have < 6) goto out; u32 v = be(p + 2); bool q = cp[p[1]] == v; if (counting) { cps[p[1]].all++; cps[p[1]].same += q; } cp[p[1]] = v; one(list ? "cp (list)" : "cp", q); p += 6; continue; }
        case 0x10: { if (have < 5) goto out; u32 w = be(p + 1), c = (w >> 16 & 15) + 1, a = w & 0xFFFF; if (have < 5 + 4 * c) goto out; bool q = true; for (u32 i = 0; i < c; i++) if (a + i < 0x1100) { u32 v = be(p + 5 + 4 * i); if (xf[a + i] != v) q = false; xf[a + i] = v; } else q = false;
            if (counting) { auto& X = xfs[a << 8 | c]; X.all++; X.same += q; } one(list ? "xf (list)" : "xf", q); p += 5 + 4 * c; continue; }
        case 0x20: case 0x28: case 0x30: case 0x38: if (have < 5) goto out; one("row"); p += 5; continue;
        case 0x40: { if (have < 9) goto out; u32 a = be(p + 1), c = be(p + 5); one("call"); p += 9; if (dry) continue; const u8* q = at(a, c); if (!q) { unknown++; continue; } if (counting) { lists++; listBytes += c; } run(q, c, true); one("back"); continue; }
        case 0x61: { if (have < 5) goto out; u32 w = be(p + 1), r = w >> 24, v = w & 0xFFFFFF, m = bp[0xFE]; bool q; if (r == 0xFE) { bp[r] = v; one("mask"); p += 5; continue; }
            if (r >= 0xE0 && r < 0xE8) { q = tev[v >> 23][r & 7] == v; tev[v >> 23][r & 7] = v; } else { v = (bp[r] & ~m) | (v & m); q = bp[r] == v; bp[r] = v; } bp[0xFE] = 0xFFFFFF; if (counting) { bps[r].all++; bps[r].same += q; }
            one(list ? "bp (list)" : "bp", q); p += 5; if (r == 0x52 && w & 0x4000 && !list) { if (counting) pictures++; else if (!dry) { counting = true; } } continue; }
        default: unknown++; if (dry) return p - s; p++; }
    }
out: return p - s; }
int main(int, char** v) {
    string d = v[1]; auto s = file(d + "/stream.bin"); m1 = file(d + "/mem1.bin"); m2 = file(d + "/mem2.bin"); for (auto& x : bp) x = 0; bp[0xFE] = 0xFFFFFF;
    size_t from = 0; dry = true;   // where a command begins
    for (; from < 100000; from++) { unknown = 0; memset(cp, 0, sizeof cp); if (run(&s[from], 60000, false) > 50000 && !unknown) break; }
    dry = false; unknown = 0; memset(cp, 0, sizeof cp); bp[0xFE] = 0xFFFFFF; run(&s[from], s.size() - from, false); const double P = max<size_t>(pictures, 1);
    printf("from %zu, %zu pictures, %zu unknown; a picture has %.0f lists of %.0f bytes, %.0f runs of filler of %.1f\n", from, pictures, unknown, lists / P, double(listBytes) / max<size_t>(lists, 1), zeroRuns / P, double(zeros) / max<size_t>(zeroRuns, 1));
    for (auto& [k, n] : kinds) printf("  %-12s %7.0f, %5.0f the same\n", k.c_str(), n.all / P, n.same / P);
    auto show = [&](const char* w, map<u32, N>& m) { vector<pair<u32, N>> l(m.begin(), m.end()); sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.second.all > b.second.all; }); printf("%s:", w); for (size_t i = 0; i < l.size() && i < 45; i++) printf(" %x %.0f/%.0f", l[i].first, l[i].second.all / P, l[i].second.same / P); puts(""); };
    show("bp", bps); show("cp", cps); show("xf (address, words)", xfs);
    vector<pair<string, size_t>> l(pairs.begin(), pairs.end()); sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.second > b.second; }); for (size_t i = 0; i < l.size() && i < 24; i++) printf("  %-28s %.0f\n", l[i].first.c_str(), l[i].second / P);
}
