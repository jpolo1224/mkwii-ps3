// frame <disc folder> <memory from 80000000> <memory from 90000000> [frames]: the game goes on for some pictures from a recorded
// memory, instruction by instruction as a Wii does it. Where it comes to a function that ours can do (game::FIRST), ours does it
// on a copy, and all it has written and the answer must be the same: with the arguments and the data of a real match.
#define main sim_main
#include "sim.cpp"
#undef main
#include <map>
#include <algorithm>
#include <chrono>
static vector<uint8_t> A1, A2, LC(0x4000), GP(0x100); static uint8_t s_none[16];
static vector<uint8_t> CHIP(1 << 26); static size_t s_chip;     // what goes to the graphics chip, byte after byte
// the pages that have been asked for since the last look: only they can have changed
static vector<uint8_t> s_seen(0x20000); static vector<u32> s_pages; static void see(u32 a) { const u32 p = (a >> 12 & 0xFFFF) | (a >> 28 == 9) << 16; if (!s_seen[p]) { s_seen[p] = 1; s_pages.push_back(p); } }
static uint8_t* spot(u32 a) { if (a - 0x80000000u < 0x20000000u) { see(a); if ((a & 4095) > 3500) see(a + 4095); } if (a - 0x80000000u < A1.size()) return &A1[a - 0x80000000u]; if (a - 0x90000000u < A2.size()) return &A2[a - 0x90000000u]; if (a - 0xE0000000u < LC.size()) return &LC[a - 0xE0000000u]; if (a >> 8 == 0xCC0080) return &CHIP[s_chip++ & (CHIP.size() - 1)]; char t[40]; snprintf(t, 40, "memory at %08X", a); throw Bad{t}; }
static uint8_t* ram(u32 a) { return spot(a); }
#define FAST_TEST
using std::uint32_t; using std::uint64_t;
namespace ours {
#include "vmx_host.h"
struct Words { uint8_t b[16]; Words(u32 a, u32 b_, u32 c, u32 d) { u32 v[4] = {a, b_, c, d}; for (int i = 0; i < 4; i++) big<u32>(b + 4 * i, v[i]); } operator const u32*() const { return reinterpret_cast<const u32*>(b); } };
#include "../../out/lift/fast_math_host.inc"
inline u32 r8(u32 a) { return *spot(a); } inline u32 r16(u32 a) { return at<uint16_t>(a); } inline u32 r32(u32 a) { return at<u32>(a); }
inline void w8(u32 a, u32 v) { *spot(a) = uint8_t(v); } inline void w16(u32 a, u32 v) { at<uint16_t>(a) = uint16_t(v); } inline void w32(u32 a, u32 v) { at<u32>(a) = v; }
inline void soon(u32) {}
static vector<uint8_t> s_sent; struct Fifo { vector<uint8_t> o; void end() { s_sent.insert(s_sent.end(), o.begin(), o.end()); o.clear(); } void b(u32 v) { o.push_back(uint8_t(v)); } void h(u32 v) { b(v >> 8); b(v); } void w(u32 v) { h(v >> 16); h(v); } void bp(u32 v) { b(0x61); w(v); } void xf(u32 r, u32 v) { b(0x10); w(r); w(v); } };
inline double root(double x) { return sqrt(x); }
#include "../../ps3/src/fast_big.cpp"
namespace draws {
#include "../../ps3/src/fast_draw.cpp"
}
}
// ---- ours against the game's: ours goes first, on the memory itself; what it wrote is noted and put back
typedef uint64_t Any(u32, u32, u32, u32, u32, u32, u32, u32, u32); typedef u32 Loop(u32, u32, u32, u32, u32, u32, u32, u32);
struct Ours { const char* name; u32 at; Any* whole; Loop* loop; const u32* to; uint32_t (*turns)(uint32_t*, uint32_t); vector<int> keeps; }; static const Ours OURS[] = {
    {"light set", game::BIG[0], ours::fast_light_set}, {"skin", game::BIG[1], ours::fast_skin}, {"bone of an animation", game::BIG[2], ours::fast_bone_of}, {"bone of a mix", game::BIG[3], ours::fast_mixed_bone}, {"bone", game::BIG[4], ours::fast_bone},
    {"matrices for drawing", game::BIG[7], ours::fast_skin}, {"shape's formats", game::BIG[5], ours::draws::fast_shape_lists}, {"shape", game::BIG[6], ours::draws::fast_shape_draw}, {"material", game::HOOKS[0], nullptr, ours::draws::fast_material, game::HOOK_TO[0]},
    {"all bones", game::LOOPS[0], nullptr, nullptr, game::LOOP_TO[0], ours::fast_all_bones, {20, 17, 29}}, {"shapes", game::LOOPS[1], nullptr, nullptr, game::LOOP_TO[1], ours::draws::fast_shapes, {22, 25}}};
static vector<uint8_t> K1, K2;       // the memory as it was
struct Diff { u32 a; uint8_t was, now; };
template <class F> static void differ(F f) { const vector<u32> pages = s_pages; for (u32 q : pages) { const int m = q >> 16; auto& A = m ? A2 : A1; auto& K = m ? K2 : K1; const u32 base = m ? 0x90000000u : 0x80000000u; if (size_t p = size_t(q & 0xFFFF) << 12; p < A.size()) { const size_t n = min<size_t>(4096, A.size() - p); if (memcmp(&A[p], &K[p], n)) for (size_t i = p; i < p + n; i++) if (A[i] != K[i]) f(base + u32(i), K[i], A[i]); } } }
struct Trial { u32 w[32]; uint64_t gives = 0; const Ours* o = nullptr; vector<Diff> ours; vector<uint8_t> sent; vector<u32> ends; u32 back = 0, sp = 0, answer = 0; size_t chip = 0; long long at = 0; };
struct Score { long ran = 0, left = 0, wrong = 0; long long steps = 0; }; static map<string, Score> s_score;
static vector<uint8_t> file(const char* n) { vector<uint8_t> b; if (FILE* f = fopen(n, "rb")) { fseek(f, 0, 2); b.resize(ftell(f)); fseek(f, 0, 0); if (fread(b.data(), 1, b.size(), f) != b.size()) b.clear(); fclose(f); } return b; }
static const char* s_only = getenv("ONLY"); static bool s_test = getenv("TEST") != nullptr;
int main(int c, char** v) {
    static Lift L; if (c < 4 || !L.load(v[1])) return 1; L.run(); A1 = file(v[2]); A2 = file(v[3]); if (A1.empty() || A2.empty()) return 1; const int frames = c > 4 ? atoi(v[4]) : 1;
    if (c > 5) { auto im = file(v[5]); if (im.size() >= L.mem.size()) { memcpy(L.mem.data(), im.data(), L.mem.size()); if (im.size() > A1.size()) A1.insert(A1.end(), im.begin() + A1.size(), im.end());  } else { puts("image too small"); return 1; } }
    static vector<u32> none; Run R(L, none, 1); R.gm.flat = spot; for (u32& x : R.g.gq) x = 0; const u32 kinds[8] = {0, 0, 0x40004, 0x50005, 0x60006, 0x70007, 0x05070507, 0x08070807}; for (int i = 0; i < 8; i++) R.g.gq[i] = kinds[i]; R.g.gk = 0xFF;
    for (u32 a = 0; a < 8; a++) L.entries.size(); using namespace ours; const u32 app = r32(0x8029FD00u + 84);   // RKSystem's scene manager
    setvbuf(stdout, nullptr, _IOLBF, 0); printf("scene manager %08X, its functions %08X\n", app, app ? r32(app) : 0); if (!app) return 1;
    map<u32, long> count, outs; long long steps = 0; string why; map<u32, long long> selfs;
    struct Fn { long calls = 0; long long own = 0, all = 0; }; unordered_map<u32, Fn> fns; struct Up { u32 fn, back; long long at; bool outer; }; vector<Up> up; unordered_map<u32, int> open; map<pair<u32, u32>, pair<long, long long>> edges;
    auto down = [&](size_t to) { while (up.size() > to) { Up& t = up.back(); Fn& f = fns[t.fn]; if (!--open[t.fn]) f.all += steps - t.at; if (up.size() > 1) { auto& e = edges[{up[up.size() - 2].fn, t.fn}]; e.first++; e.second += steps - t.at; } up.pop_back(); } };
    auto into = [&](u32 fn, u32 back) { fns[fn].calls++; open[fn]++; up.push_back({fn, back, steps, false}); };
    auto call = [&](u32 pc, u32 a, u32 b) {
        Cpu& g = R.g; for (int i = 0; i < 32; i++) g.r[i] = 0; g.r[1] = 0x80004000u - 0x100; g.r[1] = 0x93FF0000u; g.r[2] = game::SDA2; g.r[13] = game::SDA; g.r[3] = a; g.r[4] = b; g.cr = 0; g.lr = 0x80000100u; const long long from = steps; static u32 trail[64]; Trial T; size_t n = 0; down(0); into(pc, 0x80000100u);
        while (pc != 0x80000100u) {
            if (++steps - from > 8000000) { why = "no end"; break; } trail[n++ & 63] = pc; if (up.size() > 1 && pc == up.back().back) down(up.size() - 1); fns[up.back().fn].own++;
            const auto same = [&] { for (int k : T.o->keeps) if (T.w[k] != u32(g.r[k])) return false; return true; };   // a loop comes by the same place at every turn
            if (T.o && pc == T.back && u32(g.r[1]) == T.sp && same()) {
                Score& k = s_score[T.o->name]; k.steps += steps - T.at; map<u32, uint8_t> mine; for (auto& d : T.ours) mine[d.a] = d.now; bool ok = true; int shown = 0; char t[160];
                auto say = [&](u32 a, int want, int got) { if (!(a & 3) && !((want | got) & 127) && !((r32(a) | r32(a)) & 0x7FFFFFFFu)) return; /* a zero is a zero */ ok = false; if (k.wrong < 4 && shown++ < 12) { snprintf(t, 160, "  %s, call %ld: at %08X the game's %02X, ours %02X\n", T.o->name, k.ran, a, want, got); fputs(t, stdout); } };
                differ([&](u32 a, uint8_t was, uint8_t now) { if (a - (T.sp - 0x3000) < (T.o->to ? 0x30C0u : 0x3008u)) return; for (auto& e : T.ends) if (a >= e && a < ((e + 31) & ~31u)) return; /* the game copies whole lines */ auto e = mine.find(a); const int got = e == mine.end() ? was : e->second; if (e != mine.end()) mine.erase(e); if (got != now) say(a, now, got); });
                for (auto& e : mine) if (e.first - (T.sp - 0x3000) >= (T.o->to ? 0x30C0u : 0x3008u)) say(e.first, K1[0] * 0 + (e.first < 0x90000000u ? K1[e.first - 0x80000000u] : K2[e.first - 0x90000000u]), e.second);
                const size_t n = s_chip - T.chip; if (n != T.sent.size() || memcmp(&CHIP[T.chip & (CHIP.size() - 1)], T.sent.data(), n)) { ok = false; printf("  %s, call %ld: %zu bytes to the chip, ours %zu, or others\n", T.o->name, k.ran, n, T.sent.size()); }
                if (!T.o->to && T.o->at != game::BIG[0] && T.o->at != game::BIG[1] && T.o->at != game::BIG[5] && T.o->at != game::BIG[6] && T.o->at != game::BIG[7] && u32(T.gives) != u32(g.r[3])) { ok = false; if (k.wrong < 4) printf("  %s, call %ld: the game answers %08X, ours %08X\n", T.o->name, k.ran, u32(g.r[3]), u32(T.gives)); }
                if (!ok) { k.wrong++; if (T.o->at == game::OF_ONE) { const u32 a = T.w[3], n = r16(r32(a + 20) + 2 * T.w[5]), file = r32(a + 44), d = file + r32(file + 16), e = d + r32(d + 16 * (n + 1) + 20); { const u32 to = T.w[4];  printf("  to %08X answer %08X\n   game", to, u32(g.r[3])); for (int q = 0; q < 19; q++) printf(" %g", double(ours::big_ones::f(to + 4 * q))); printf("\n   ours"); for (int q = 0; q < 19; q++) { u32 v = 0; for (int b = 0; b < 4; b++) { auto e = mine.find(to + 4 * q + b); const u32 a = to + 4 * q + b; v = v << 8 | (e != mine.end() ? e->second : *spot(a)); } float y; memcpy(&y, &v, 4); printf(" %g", y); } puts(""); } printf("  bone %u: animation %08X %08X", T.w[5], r32(a + 24), r32(file + 28)); for (int q = 0; q < 14; q++) printf(" %08X", r32(e + 4 * q)); puts(""); } }
                static map<string, int> turns; if (T.o->turns || T.o->loop) turns[string(T.o->name) + " " + to_string(int(find(T.o->to, T.o->to + 5, T.back) - T.o->to) + 1)]++; if (getenv("WAYS") && T.o->to) { for (auto& e : turns) printf("%s: %d  ", e.first.c_str(), e.second); puts(""); }
                T.o = nullptr;
            }
            if (s_test && !T.o) for (auto& o : OURS) if (pc == o.at && (!s_only || strstr(s_only, o.name))) {
                Score& k = s_score[o.name]; k.ran++; if (K1.empty()) { K1 = A1; K2 = A2; } else differ([&](u32 a, uint8_t, uint8_t now) { (a < 0x90000000u ? K1[a - 0x80000000u] : K2[a - 0x90000000u]) = now; }); for (u32 q : s_pages) s_seen[q] = 0; s_pages.clear();
                s_sent.clear(); u32 x[8]; u32 w[32]; for (int i = 0; i < 32; i++) w[i] = u32(g.r[i]); for (int i = 0; i < 8; i++) x[i] = u32(g.r[(o.loop ? 25 : 3) + i]); if (o.loop) x[7] = u32(g.r[1]);
                const uint64_t r = o.turns ? o.turns(w + 14, u32(g.r[1])) : o.loop ? o.loop(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7]) : o.whole(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7], u32(g.r[1]));
                if (o.to ? r == 0 : r == ~0ull) { k.left++; differ([&](u32 a, uint8_t, uint8_t) { printf("  %s wrote at %08X and left it\n", o.name, a); k.wrong++; });
                    // as on the PS3: a call has gone over these registers, and only what HOOK_BACK names is there again
                    if (o.loop) { g.r[0] = 0xDEAD0000u; for (int i = 3; i < 13; i++) g.r[i] = 0xDEAD0000u; for (int i = 0; i < 5; i++) { const int from = game::HOOK_BACK[0][i]; g.r[3 + i] = from ? g.r[from] : 0; } }
                    break; }
                T.ends.clear(); if (o.at == game::BIG[1] || o.at == game::BIG[7]) { T.ends = {x[0] + 48 * x[4]}; if (x[1]) T.ends.push_back(x[1] + 36 * x[4]); if (x[7]) T.ends.push_back(x[7] + 48 * x[4]); }
                T.ours.clear(); differ([&](u32 a, uint8_t was, uint8_t now) { T.ours.push_back({a, was, now}); }); for (auto& d : T.ours) *spot(d.a) = d.was;
                static const bool fault = getenv("FAULT") != nullptr; if (fault && k.ran % 50 == 7 && !T.ours.empty()) T.ours.back().now ^= 1;   // is a wrong byte found?
                T.sent = s_sent; T.chip = s_chip; T.o = &o; T.back = o.to ? o.to[r - 1] : u32(g.lr); T.sp = u32(g.r[1]); T.at = steps; T.gives = r; memcpy(T.w, w, sizeof w); break;
            }
            static const bool s_own = getenv("OWN") != nullptr; bool done = false;                  // ours does it, and the game goes on
            if (s_own) for (auto& o : OURS) if (pc == o.at) {
                s_sent.clear(); u32 x[8]; u32 w[32]; for (int i = 0; i < 32; i++) w[i] = u32(g.r[i]); for (int i = 0; i < 8; i++) x[i] = u32(g.r[(o.loop ? 25 : 3) + i]); if (o.loop) x[7] = u32(g.r[1]);
                const uint64_t r = o.turns ? o.turns(w + 14, u32(g.r[1])) : o.loop ? o.loop(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7]) : o.whole(x[0], x[1], x[2], x[3], x[4], x[5], x[6], x[7], u32(g.r[1]));
                Score& k = s_score[o.name]; k.ran++; if (o.to ? r == 0 : r == ~0ull) { k.left++; break; }
                for (uint8_t b : s_sent) CHIP[s_chip++ & (CHIP.size() - 1)] = b; if (!o.to) g.r[3] = r; if (o.turns) for (int i = 14; i < 32; i++) g.r[i] = w[i]; pc = o.to ? o.to[r - 1] : u32(g.lr); done = true; break;
            }
            if (done) continue;
            if (pc == 0x801A1818u || pc == 0x801A17F4u) { const u32 to = u32(g.r[3]), at = u32(g.r[4]), k = (u32(g.r[5]) & 127 ? u32(g.r[5]) & 127 : 128) * 32; for (u32 i = 0; i < k; i++) *spot((to & ~31u) + i) = *spot((at & ~31u) + i); pc = u32(g.lr); continue; }
            if (pc == 0x8016EA10u || pc == 0x801B994Cu || pc == 0x801A18E8u) { pc = u32(g.lr); continue; }   // the graphics chip is through, and the screen has moved on
            if (pc == 0x801AA918u || pc == 0x801A9D90u) { printf("  waits at %08X, called from %08X\n", pc, u32(g.lr)); why = "waits"; break; }
            if (pc - game::MEM1 >= L.mem.size() || pc < 0x80001000u) { char t[40]; snprintf(t, 40, "went to %08X", pc); why = t; break; }
            const u32 w = game::be32(&L.mem[pc - game::MEM1]); D i(w); count[pc]++;
            if (w == 0x44000002u || (w & 0xFC0007FEu) == 0x7C000124u) { pc += 4; continue; } if ((w & 0xFC0007FEu) == 0x7C0000A6u) { g.r[i.d] = 0x8000; pc += 4; continue; }
            if (i.op == 31 && i.x == 371) { g.r[i.d] = u32(steps / 12); pc += 4; continue; }                                       // the clock
            if (i.op == 31 && i.x == 339) if (const int n = (w >> 16 & 31) | (w >> 6 & 0x3E0); n >= 912 && n < 920) { g.r[i.d] = g.gq[n - 912]; pc += 4; continue; }
            if (const u32 x = w >> 1 & 63; i.op == 4 && (x == 6 || x == 7 || x == 38 || x == 39)) {   // packed, with the place in two registers
                const u32 at = (i.a ? u32(g.r[i.a]) : 0) + u32(g.r[i.b]), k = (x & 1 ? 60u : 56u) << 26 | u32(i.d) << 21 | 12u << 16 | (w >> 10 & 1) << 15 | (w >> 7 & 7) << 12; for (int q = 0; q < 4; q++) L.mem[0x200 + q] = uint8_t(k >> (24 - 8 * q));
                const u64 was = g.r[12]; g.r[12] = at; try { R.guest(0x80000200u); } catch (Out&) { char t[120]; snprintf(t, 120, "packed at %08X, format %08X, last %08X", at, u32(g.gq[w >> 7 & 7]), R.last); why = t; break; } g.r[12] = was; if (x > 32) g.r[i.a] = at; pc += 4; R.gw.clear(); continue; }
            const u32 at_ = pc; try { pc = R.guest(pc); if (w & 1 && (i.op == 18 || i.op == 16 || i.op == 19) && pc != at_ + 4) into(pc, at_ + 4); }
            catch (Out&) { outs[pc]++; if (i.op >= 32 && i.op <= 55) { if (i.op < 36 || (i.op > 39 && i.op < 44)) g.r[i.d] = 0; pc += 4; } else if (i.op == 31) { if (i.x == 339 || i.x == 23 || i.x == 87 || i.x == 279) g.r[i.d] = 0; pc += 4; } else if (i.op == 19 && i.x == 528) { pc = u32(g.ctr); if (w & 1) into(pc, at_ + 4); } else { char t[90]; snprintf(t, 90, "stopped at %08X (%08X)", pc, w); why = t; break; } }
            catch (Bad& e) { char t[60]; snprintf(t, 60, "%08X: ", pc); why = t + e.s; break; }
            for (auto& x : R.gw) if (x.a >> 8 == 0xCC0080) for (int b = x.n - 1; b >= 0; b--) CHIP[s_chip++ & (CHIP.size() - 1)] = uint8_t(x.v >> 8 * b);
            R.gw.clear();
        }
        down(0);
        if (!why.empty()) { printf("%s after %lld\n", why.c_str(), steps - from); for (size_t k = n > 40 ? n - 40 : 0; k < n; k++) printf(" %08X", trail[k & 63]); puts(""); u32 sp = u32(g.r[1]); for (int k = 0; k < 14; k++) try { printf(" < %08X", r32(sp + 4)); sp = r32(sp); } catch (Bad&) { break; } puts(""); }
        return why.empty(); };
    int ran = 0; auto t0 = chrono::steady_clock::now();
    for (int f = 0; f < frames; f++) { const long long a = steps; if (!call(0x8023AADCu, app, 0)) break; const long long b = steps; if (!call(0x8023AB28u, app, 0)) break; ran++; printf("frame %d: %lld instructions, then %lld for drawing\n", f, b - a, steps - b); }
    printf("%.1f s\n", chrono::duration<double>(chrono::steady_clock::now() - t0).count()); for (auto& o : outs) if (o.second) printf("  left out at %08X (%08X): %ld\n", o.first, game::be32(&L.mem[o.first - game::MEM1]), o.second);
    for (auto& e : s_score) printf("%s: %ld calls, %ld left to the game, %ld wrong; %.0f of the game's instructions a picture\n", e.first.c_str(), e.second.ran, e.second.left, e.second.wrong, double(e.second.steps) / max(ran, 1));
    if (FILE* o = fopen("out/frame-fns.txt", "w")) { fprintf(o, "frames %d\n", ran); for (auto& f : fns) fprintf(o, "f %08x %ld %lld %lld\n", f.first, f.second.calls, f.second.own, f.second.all); for (auto& e : edges) fprintf(o, "e %08x %08x %ld %lld\n", e.first.first, e.first.second, e.second.first, e.second.second); fclose(o); }
    if (FILE* o = fopen("out/frame-count.txt", "w")) { for (auto& e : count) fprintf(o, "%08x %ld\n", e.first, e.second); fclose(o); }
    return why.empty() ? 0 : 1;
}
