// waits <x.ev> <map.bin> <MAP.txt> [n] [KB of the second cache]: which functions wait for memory how long, by a recording (tools/events.py) through tools/ahead.cpp's caches
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace std; typedef uint32_t u32;
struct C { u32 sets, ways; vector<u32> tag; vector<uint64_t> at; uint64_t now = 0; C(u32 size, u32 w) : sets(size / 128 / w), ways(w), tag(sets * w, ~0u), at(sets * w) {}
  bool touch(u32 l, bool make = true) { u32 s = l % sets * ways, o = s; now++; for (u32 i = s; i < s + ways; i++) { if (tag[i] == l) { at[i] = now; return true; } if (at[i] < at[o]) o = i; } if (make) { tag[o] = l; at[o] = now; } return false; } };
int main(int c, char** v) {
  FILE* f = fopen(v[1], "rb"); vector<u32> e; u32 b[4096]; size_t n; while ((n = fread(b, 4, 4096, f)) > 0) e.insert(e.end(), b, b + n); fclose(f);
  f = fopen(v[2], "rb"); vector<u32> m; while ((n = fread(b, 4, 4096, f)) > 0) for (size_t i = 0; i < n; i++) m.push_back(__builtin_bswap32(b[i])); fclose(f);
  map<u32, u32> line; for (size_t i = 0; i + 1 < m.size(); i += 2) line.emplace((m[i + 1] & ~3u) >> 7, m[i]);
  vector<pair<u32, string>> name; char l[600]; f = fopen(v[3], "r"); while (fgets(l, sizeof l, f)) { char* s = strchr(l, ' '); if (!s) continue; s[strcspn(s, "\n")] = 0; name.push_back({(u32)strtoul(l, 0, 16), s + 1}); } fclose(f); sort(name.begin(), name.end());
  const size_t N = c > 4 ? atoi(v[4]) : 50; const u32 K = c > 5 ? atoi(v[5]) : 512;
  C i1(32 << 10, 2), d1(32 << 10, 4), l2(K << 10, 8); map<u32, double> ready; double clock = 0, code = 0, data = 0, work = 0; struct S { double code = 0, data = 0, work = 0; }; struct P { double w = 0; u32 n = 0, miss = 0; }; map<u32, P> at; map<string, S> by; string now = "?"; u32 lastPlace = 0;
  auto fn = [&](u32 a) { auto i = upper_bound(name.begin(), name.end(), make_pair(a, string("\x7f"))); return i == name.begin() ? string("?") : (--i)->second; };
  map<u32, vector<int>> asks; if (const char* q = getenv("ASKS")) { f = fopen(q, "r"); u32 p; int d; while (fgets(l, sizeof l, f)) if (sscanf(l, "%x %d", &p, &d) == 2) asks[p].push_back(d); fclose(f); }
  const size_t half = e.size() / 4 / 6; double w0 = 0;
  for (size_t q = 0; q + 3 < e.size(); q += 4) { const u32 kind = e[q], a = e[q + 2]; const double t = e[q + 3] / 10.0; const bool on = q / 4 > half; if (q / 4 == half) { w0 = clock; code = data = work = 0; by.clear(); at.clear(); } clock += t; work += t; if (on) by[now].work += t;
    if (kind == 2) { const u32 L = a >> 7; if (!d1.touch(L)) ready[L] = clock + (l2.touch(L) ? 40 : 450); continue; }
    if (kind == 3) { const u32 L = a; auto i = line.upper_bound(L & 0xFFFFFF); (void)i; auto j = line.find(L & 0x00FFFFFF); if (j == line.end()) j = line.find(L - 0x02000000); if (j != line.end()) now = fn(j->second); if (!i1.touch(L)) { double w = l2.touch(L) ? 40 : 450; code += w; clock += w; by[now].code += w; } continue; }
    if (auto w = asks.find(e[q + 1]); w != asks.end()) for (int d : w->second) { clock += 2; const u32 L = (a + d) >> 7; if (!d1.touch(L)) ready[L] = clock + (l2.touch(L) ? 40 : 450); }
    const u32 L = a >> 7; if (e[q + 1]) now = fn(e[q + 1]); P& pl = at[e[q + 1]]; pl.n += on; if (kind == 1) { d1.touch(L, false); l2.touch(L); continue; }
    if (d1.touch(L)) { auto r = ready.find(L); if (r != ready.end()) { if (r->second > clock) { const double w = r->second - clock; clock += w; data += w; by[now].data += w; if (on) pl.w += w; } ready.erase(r); } }
    else { if (on) { pl.miss++; pl.w += 450; } const double w = l2.touch(L) ? 40 : 450; clock += w; data += w; by[now].data += w; } }
  printf("%.0f cycles: work %.0f, code %.0f, data %.0f\n", clock - w0, work, code, data);
  vector<pair<double, string>> o; for (auto& x : by) o.push_back({x.second.code + x.second.data, x.first}); sort(o.rbegin(), o.rend()); double sum = 0;
  for (size_t i = 0; i < N && i < o.size(); i++) { const S& s = by[o[i].second]; sum += o[i].first; printf("%5.1f%% %5.1f%% code %8.0f data %8.0f work %8.0f %s\n", 100 * o[i].first / (code + data), 100 * sum / (code + data), s.code, s.data, s.work, o[i].second.substr(0, 60).c_str()); }
  if (getenv("PLACES")) { vector<pair<double, u32>> z; for (auto& x : at) z.push_back({x.second.w, x.first}); sort(z.rbegin(), z.rend()); for (size_t i = 0; i < 90 && i < z.size(); i++) printf("%08X %7.0f %5u misses of %5u  %s\n", z[i].second, z[i].first, at[z[i].second].miss, at[z[i].second].n, fn(z[i].second).substr(0, 60).c_str()); }
}
