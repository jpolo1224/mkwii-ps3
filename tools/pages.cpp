// pages <x.ev>...: what a recorded picture of the game's side waits for on a PS3, by kind, page lookups too. A PS3's processor keeps
// 64 places of 4 KB for code and 64 for data (2 ways each); one that is not there costs about 30 cycles. SHARE=1: half of all
// caches, as when the drawing thread runs beside it. clang++ -O3 -std=c++17 -o out/pages tools/pages.cpp
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <vector>
using namespace std; using u32 = uint32_t; struct Ev { u32 kind, pc, a, w; };
struct Cache { u32 sets, ways; vector<u32> t; Cache(u32 n, u32 w) : sets(n / w), ways(w), t(n, ~0u) {}
    bool touch(u32 x, bool make = true) { u32* s = &t[x % sets * ways]; for (u32 i = 0; i < ways; i++) if (s[i] == x) { for (; i; i--) s[i] = s[i - 1]; s[0] = x; return true; } if (make) { for (u32 i = ways - 1; i; i--) s[i] = s[i - 1]; s[0] = x; } return false; } };
int main(int c, char** v) {
    const u32 h = getenv("SHARE") ? 2 : 1; printf("%-14s %8s %8s | %7s %7s %7s %7s %7s %7s | total ms; lines of code and data, pages of code and data\n", "", "events", "compute", "codeL2", "codeRAM", "dataL2", "dataRAM", "codepg", "datapg");
    for (int i = 1; i < c; i++) {
        vector<Ev> e; FILE* f = fopen(v[i], "rb"); if (!f) return 1; fseek(f, 0, 2); e.resize(ftell(f) / 16); rewind(f); if (fread(e.data(), 16, e.size(), f) != e.size()) return 1; fclose(f); if (e.empty()) continue;
        Cache i1(256 / h, 2), d1(256 / h, 4), l2(4096 / h, 8), ie(64 / h, 2), de(64 / h, 2); double w = 0, x[6] = {}; set<u32> cl, dl, cp, dp;
        for (const Ev& q : e) { w += q.w / 10.0;
            if (q.kind == 3) { cl.insert(q.a); cp.insert(q.a >> 5); if (!ie.touch(q.a >> 5)) x[4] += 30; if (!i1.touch(q.a)) { if (l2.touch(q.a)) x[0] += 40; else x[1] += 450; } continue; }
            const u32 l = q.a >> 7; dl.insert(l); dp.insert(l >> 5); if (!de.touch(l >> 5)) x[5] += 30;
            if (q.kind == 1) { d1.touch(l, false); l2.touch(l); continue; }
            if (!d1.touch(l)) { if (l2.touch(l)) x[2] += 40; else if (q.kind != 2) x[3] += 450; } }
        double all = w; for (double y : x) all += y; const char* n = strrchr(v[i], '/'); printf("%-14s %8zu %8.2f |", n ? n + 1 : v[i], e.size(), w / 3.2e6); for (double y : x) printf(" %7.2f", y / 3.2e6); printf(" | %.2f; %zu %zu %zu %zu\n", all / 3.2e6, cl.size(), dl.size(), cp.size(), dp.size());
    }
}
