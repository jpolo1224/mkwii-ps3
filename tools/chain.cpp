// chain <asks.txt> <mark, hex> <level.ev>...: how much is won when a load remembers the addresses it had in the last picture, one after
// another, and asks for the one some places on. A recording has one whole picture, from one time the mark is reached to the next: it is
// learned from; what follows, the beginning of the next one, is what counts. The model is that of tools/ahead.cpp; a remembered address
// costs seven instructions and lies in memory itself. Out: place, distance, places a picture, cycles saved. clang++ -O3 -std=c++17
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>
#include <unordered_map>
#include <vector>
using namespace std; using u32 = uint32_t; using u64 = uint64_t; struct Ev { u32 kind, pc, a, w; };
template <int WAYS> struct Cache { u32 sets; vector<u32> t; explicit Cache(u32 size) : sets(size / 128 / WAYS), t(sets * WAYS, ~0u) {}
    bool touch(u32 line, bool make = true) { u32* s = &t[line % sets * WAYS]; for (int i = 0; i < WAYS; i++) if (s[i] == line) { for (; i; i--) s[i] = s[i - 1]; s[0] = line; return true; } if (make) { for (int i = WAYS - 1; i; i--) s[i] = s[i - 1]; s[0] = line; } return false; } };
struct Level { vector<Ev> e; size_t m1, m2; }; unordered_map<u32, vector<int>> asks;
struct Out { double clock = 0; unordered_map<u32, double> wait; unordered_map<u32, u32> visits; };
static Out run(const Level& l, const map<u32, int>& chains) {
    Cache<4> d1(32 << 10); Cache<8> l2(256 << 10); Cache<2> i1(32 << 10); Out o; double clock = 0, from = 0; unordered_map<u32, double> ready; ready.reserve(1 << 14);
    auto ask = [&](u32 a) { const u32 line = a >> 7; if (d1.touch(line)) return; ready[line] = clock + (l2.touch(line) ? 40 : 450); };
    auto load = [&](u32 a) { const u32 line = a >> 7; const double was = clock; if (d1.touch(line)) { auto r = ready.find(line); if (r != ready.end()) { if (r->second > clock) clock = r->second; ready.erase(r); } } else { ready.erase(line); clock += l2.touch(line) ? 40 : 450; } return clock - was; };
    struct S { vector<u32> t; size_t i = 0; u32 base; int d; }; unordered_map<u32, S> st; { u32 b = 0xD0000000; for (auto& [p, d] : chains) { S s; s.t.assign(8192, 0); s.base = b; s.d = d; b += 65536; st[p] = s; } }
    for (size_t i = 0; i < l.e.size(); i++) {
        if (i == l.m1 || i == l.m2) for (auto& [p, s] : st) s.i = 0; const bool counts = i >= l.m2; if (i == l.m2) from = clock;
        const Ev& e = l.e[i]; clock += e.w / 10.0; const u32 line = e.a >> 7;
        if (e.kind == 2) { ask(e.a); continue; } if (e.kind == 3) { if (!i1.touch(e.a)) clock += l2.touch(e.a) ? 40 : 450; continue; }
        if (auto w = asks.find(e.pc); w != asks.end()) for (int d : w->second) { clock += 4; ask(e.a + d); }
        if (e.kind == 1) { d1.touch(line, false); l2.touch(line); continue; }
        if (!st.empty()) if (auto w = st.find(e.pc); w != st.end()) { S& s = w->second; clock += 7; load(s.base + 4 * u32(s.i)); if (s.i + s.d < 8192) { load(s.base + 4 * u32(s.i + s.d)); if (s.t[s.i + s.d]) ask(s.t[s.i + s.d]); s.t[s.i] = e.a; s.i++; } }
        const double w = load(e.a); if (counts) { o.wait[e.pc] += w; o.visits[e.pc]++; }
    }
    o.clock = clock - from; return o;
}
int main(int c, char** v) {
    { FILE* f = fopen(v[1], "r"); char line[200]; u32 a; int d; while (f && fgets(line, sizeof line, f)) if (sscanf(line, "%x %d", &a, &d) == 2) asks[a].push_back(d); if (f) fclose(f); }
    const u32 mark = strtoul(v[2], 0, 16); vector<Level> l(c - 3); for (int i = 3; i < c; i++) { FILE* f = fopen(v[i], "rb"); fseek(f, 0, SEEK_END); l[i - 3].e.resize(ftell(f) / 16); rewind(f); fread(l[i - 3].e.data(), 16, l[i - 3].e.size(), f); fclose(f); vector<size_t> m; for (size_t k = 0; k < l[i - 3].e.size(); k++) if (l[i - 3].e[k].pc == mark && l[i - 3].e[k].kind == 3 && (m.empty() || k > m.back() + 1000)) m.push_back(k); l[i - 3].m1 = m[0]; l[i - 3].m2 = m[1]; }
    auto all = [&](const map<u32, int>& ch) { vector<Out> o(l.size()); vector<thread> t; for (size_t i = 0; i < l.size(); i++) t.emplace_back([&, i] { o[i] = run(l[i], ch); }); for (auto& x : t) x.join(); return o; };
    auto sum = [](const vector<Out>& o) { double s = 0; for (auto& x : o) s += x.clock; return s; };
    auto base = all({}); const double b0 = sum(base); double part = 0; for (auto& x : l) part += x.e.size() - x.m2; printf("# beginning: %.0f cycles over %.2f pictures' worth\n", b0, part / 1.17e6);
    map<u32, double> wait; map<u32, u32> visits; for (auto& o : base) { for (auto& [p, w] : o.wait) wait[p] += w; for (auto& [p, n] : o.visits) visits[p] += n; }
    vector<pair<double, u32>> top; for (auto& [p, w] : wait) if (w > 450 * 3 * l.size() && w / visits[p] > 25) top.push_back({w, p}); sort(top.rbegin(), top.rend()); printf("# %zu places wait enough\n", top.size());
    if (getenv("TOP")) { for (size_t q = 0; q < top.size() && q < size_t(atoi(getenv("TOP"))); q++) printf("%08X %.0f %u\n", top[q].second, top[q].first / l.size(), visits[top[q].second] / u32(l.size())); double t = 0; for (auto& [p, w] : wait) t += w; printf("# all waits of loads %.0f\n", t / l.size()); return 0; }
    map<u32, int> have; double now = b0; const int B = getenv("AT") ? atoi(getenv("AT")) : 16;
    for (size_t k = 0; k < top.size() && k < size_t(getenv("MOST") ? atoi(getenv("MOST")) : 200); k += B) {   // several at a time; for each the distance that leaves it waiting least
        map<u32, int> best; map<u32, double> least; const int D[] = {1, 2, 3, 5, 8};
        for (int d : D) { auto t = have; for (size_t q = k; q < k + B && q < top.size(); q++) t[top[q].second] = d; auto o = all(t); for (size_t q = k; q < k + B && q < top.size(); q++) { const u32 p = top[q].second; double w = 0; for (auto& x : o) { auto it = x.wait.find(p); if (it != x.wait.end()) w += it->second; } w += 9.0 * visits[p]; if (!least.count(p) || w < least[p]) { least[p] = w; best[p] = d; } } }
        auto t = have; for (size_t q = k; q < k + B && q < top.size(); q++) { const u32 p = top[q].second; if (least[p] < 0.75 * top[q].first) t[p] = best[p]; }
        const double n = sum(all(t)); printf("# %zu: %.0f, %zu chains\n", k + B, n, t.size()); fflush(stdout); if (n < now) { now = n; have = t; }
    }
    for (auto& [p, d] : have) printf("%08X %d %u %.0f\n", p, d, visits[p], wait[p]); printf("# %.0f -> %.0f, %.1f%%\n", b0, now, 100 * (b0 - now) / b0);
}
