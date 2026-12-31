// The patches of a mod (a Gecko code list, .gct) put into the game before it is converted. On a Wii a small program walks the
// list at every picture: it writes numbers into memory, and into the game's code; a hook becomes a jump out of the game's code
// to instructions that lie in the list itself. Converted code cannot be changed while it runs, so whatever the list does to
// code is done here, once, and the instructions in the list are converted like the game's own. What it does to anything else is
// left for the PS3 to do at every picture; what cannot be told ahead of time is counted and named, never passed over.
#include "lift.h"
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
using namespace std; typedef uint32_t u32;

namespace {
// The walk is the one that the Wii's program for these lists makes, instruction by instruction the same (USB Loader GX's
// codehandleronly, entry 800018A8), only that it goes over the image. Values that come from memory which is not code may be
// others by the time the game runs: what rests on them is marked, and code changed because of them is named.
struct Walk {
    Lift& l; const u32 list, size; vector<game::Range> bodies; map<string, int> n; map<string, vector<u32>> where; bool first = true;
    int inside = 0; std::map<u32, u32> put; vector<game::Range> laid; vector<std::pair<u32, vector<uint8_t>>> away; std::set<u32> small, kept;  // kept: addresses the list writes into memory
    struct V { u32 v = 0; bool sure = true; };
    V ba{0x80000000u}, po{0x80000000u}, gr[16]; V blockAt[16], blockN[16]; u32 off = 0, guess = 0; // a bit for each condition in another: does not hold; is a guess
    bool code(u32 a) const { for (int k = 0; k < l.im.codes; k++) if (a >= l.im.code[k].from && a < l.im.code[k].to) return true; return false; }
    bool there(u32 a, u32 s) const { return a >= game::MEM1 && a < game::IMAGE_END && s <= game::IMAGE_END - a; }
    bool mine(u32 a) const { return a >= list && a < list + size; }
    u32 word(u32 a) const { return game::be32(&l.mem[a - game::MEM1]); }
    void say(const char* what, u32 at) { n[what]++; auto& v = where[what]; if (v.size() < 4000) v.push_back(at); }
    V read(V a, u32 s) { V r; if (!a.sure || !there(a.v, s)) { r.sure = false; if (there(a.v, s)) for (u32 k = 0; k < s; k++) r.v = r.v << 8 | l.mem[a.v - game::MEM1 + k]; return r; } for (u32 k = 0; k < s; k++) r.v = r.v << 8 | l.mem[a.v - game::MEM1 + k]; r.sure = code(a.v) || mine(a.v); return r; }
    void write(u32 at, V a, const uint8_t* p, u32 s, bool sure = true) {
        if (!there(a.v, s)) { say(a.sure ? "writes beyond the image (left for the console)" : "writes by way of a pointer (left for the console)", at); return; }
        bool any = false; for (u32 k = 0; k < s; k += 1) if (code(a.v + k)) { any = true; break; }
        if (!any && first && a.sure && sure && s >= 4 && !(a.v & 3)) away.push_back({a.v, vector<uint8_t>(p, p + s)});
        if (!any) { if (a.sure && sure && !guess && mine(a.v)) memcpy(&l.mem[a.v - game::MEM1], p, s); say(a.sure ? "writes to memory (left for the console)" : "writes by way of a pointer (left for the console)", at); return; }
        if (!a.sure) { say("MAY CHANGE CODE by way of a pointer", at); return; }
        if (!memcmp(&l.mem[a.v - game::MEM1], p, s)) { say("code that is so already", at); return; }
        if (!sure) { say("CHANGES CODE to a value only known while it runs", at); return; }
        if (inside && first) say("CHANGES CODE under a condition", at);
        for (u32 k = 0; k < s; k++) { auto e = put.insert({(a.v + k) & ~3u, at}); if (!e.second && e.first->second != at && first) { say("CHANGES CODE that was changed before", at); e.first->second = at; } }
        memcpy(&l.mem[a.v - game::MEM1], p, s); say("changes of code put in", at);
    }
    void write(u32 at, V a, V v, u32 s = 4) { uint8_t b[4]; game::put32(b, v.v); write(at, a, b + 4 - s, s, v.sure); }
    bool walk() {
        u32 pc = list + 8; long steps = 0;
        for (;; ) {
            if (pc < list || pc + 8 > list + size) { say("LEFT THE LIST", pc); return true; }
            if (++steps > 4000000) { fprintf(stderr, "a code list without an end\n"); return false; }
            const u32 at = pc, w = word(pc), v = word(pc + 4), g = w >> 29, t = w >> 25 & 7, by = w & 0x01FFFFFFu; const bool p = w >> 28 & 1; pc += 8;
            const bool on = !(off & 1); V base = p ? po : V{ba.v & 0xFE000000u, ba.sure}; V a{base.v + by, base.sure};
            auto condition = [&](V x, V y, u32 mask, int how, bool half) {
                (void)x; (void)y; (void)mask; (void)how; (void)half; if (w & 1) inside--; inside = (inside < 0 ? 0 : inside) + 1; };  // each is taken as holding: a condition cannot take a hook out again here
            if (g == 0) {
                if (t == 3) { if (v > list + size - pc) return false; if (on) { const vector<uint8_t> b(&l.mem[pc - game::MEM1], &l.mem[pc - game::MEM1] + v); write(at, a, b.data(), v); } pc += (v + 7) & ~7u; continue; }
                if (t > 3) { const u32 c = word(pc), up = word(pc + 4), kind = c >> 28; pc += 8; if (t != 4) say("SERIAL WRITES OF AN UNUSUAL KIND", at); if (on) for (u32 q = 0; q <= (c >> 16 & 0xFFF); q++) write(at, {a.v + q * (c & 0xFFFF), a.sure}, {v + q * up}, kind == 0 ? 1 : kind == 1 ? 2 : 4); continue; }
                if (!on) continue;
                if (t == 2) { a.v &= ~3u; write(at, a, {v}); continue; }
                const u32 m = (v >> 16) + 1; vector<uint8_t> b(m << t); for (u32 q = 0; q < m; q++) if (t) game::put16(&b[2 * q], v & 0xFFFF); else b[q] = uint8_t(v); write(at, a, b.data(), u32(b.size())); continue;
            }
            if (g == 1) { V x, y; const bool half = t >= 4; condition(x, y, ~(v >> 16) & 0xFFFF, t & 3, half); if (first) say("conditions", at); continue; }
            if (g == 2) { if (!on) continue; const bool isPo = t >= 4; V& r = isPo ? po : ba; const u32 k = t & 3, q = w & 15; V x{v};
                if (k == 3) { x = {pc + u32(int32_t(int16_t(w & 0xFFFF)))}; }
                else { if (w >> 12 & 1) { x.v += gr[q].v; x.sure &= gr[q].sure; } if (k == 2) { if (r.sure && !(r.v & 3)) kept.insert(r.v); write(at, {base.v + x.v, base.sure && x.sure}, r); continue; } if (w >> 16 & 1) { x.v += base.v; x.sure &= base.sure; } if (k == 0) x = read(x, 4); }
                if (w >> 20 & 1) { x.v += r.v; x.sure &= r.sure; } if (guess) x.sure = false; r = x; continue; }
            if (g == 3) { const u32 b = v & 15, s = w >> 20 & 3; 
                if (t >= 2) { if (s == 1) continue;
                    if (t == 2) { pc = blockAt[b].v; continue; } if (t > 3) blockAt[b] = {pc}; pc += u32(int32_t(int16_t(w & 0xFFFF))) * 8; continue; }
                if (!on) continue; if (t == 0) { blockAt[b] = {pc}; blockN[b] = {w & 0xFFFF}; continue; } if (blockN[b].v) { blockN[b].v--; pc = blockAt[b].v; } continue; }
            if (g == 4) { if (!on) continue; V& r = gr[w & 15]; const u32 how = w >> 20 & 3; const bool rel = w >> 16 & 1;
                if (t == 0) { V x{v}; if (rel) { x.v += base.v; x.sure &= base.sure; } if (how & 1) { x.v += r.v; x.sure &= r.sure; } if (guess) x.sure = false; r = x; continue; }
                if (t <= 2) { V x{v}; if (rel) { x.v += base.v; x.sure &= base.sure; } const u32 s = how == 0 ? 1 : how == 1 ? 2 : 4; if (t == 1) { r = read(x, s); if (guess) r.sure = false; } else for (u32 q = 0; q <= (w >> 4 & 0xFFF); q++) write(at, {x.v + q * s, x.sure}, r, s); continue; }
                if (t <= 4) { r.sure = false; say("SUMS IN THE LIST", at); continue; }
                { auto side = [&](u32 i) { V x = i == 15 ? base : gr[i]; return x; }; V to = side(w & 15), from = side(w >> 4 & 15); (t == 5 ? to : from).v += v; const u32 s = w >> 8 & 0xFFFF; (void)s; say("memory copied (left for the console)", at); if (there(to.v, s ? s : 1)) for (u32 q = 0; q < s; q++) if (code(to.v + q)) { say("COPIES INTO CODE", at); break; } continue; } }
            if (g == 5) { say("CONDITIONS BETWEEN PLACES IN MEMORY", at); condition({0, false}, {0, false}, ~0u, t & 3, true); continue; }
            if (g == 6) {
                if (t == 0) { const u32 m = v * 8; if (m > list + size - pc) return false; if (on && first) { bodies.push_back({pc, pc + m}); l.entries.insert(pc); say("pieces of code run at every picture", at); if (guess) say("PIECES OF CODE RUN under a condition that is a guess", at); } pc += m; continue; }
                if (t == 1 || t == 2) { const u32 m = v * 8, body = pc; if (!m || m > list + size - pc) return false; pc += m; if (!on) { if (first) say("hooks whose condition does not hold", at); continue; } a.v &= ~3u;
                    if (!a.sure) { say("HOOKS AT A PLACE ONLY KNOWN WHILE IT RUNS", at); continue; } if (!there(a.v, 4)) { if (first) say("HOOKS OUTSIDE THE IMAGE", at); continue; } if (first && !code(a.v)) { small.insert(a.v); say("jumps laid where no code was", at); } if (inside && first) say("HOOKS under a condition", at);
                    if (first) { auto e = put.insert({a.v, at}); if (!e.second) say("HOOKS where code was changed before", at); }
                    game::put32(&l.mem[body + m - 4 - game::MEM1], 0x48000000u | ((a.v + 4 - (body + m - 4)) & 0x03FFFFFCu)); game::put32(&l.mem[a.v - game::MEM1], 0x48000000u | ((body - a.v) & 0x03FFFFFCu));
                    if (first) { bodies.push_back({body, body + m}); say("hooks put in", at); } continue; }
                if (t == 3) { if (!on) continue; a.v &= ~3u; V x{0x48000000u | (((v & ~3u) - a.v) & 0x03FFFFFCu) | (w & 1)}; if (first) say("jumps", at); write(at, a, x); continue; }
                if (t == 6) { say("SWITCHES", at); continue; }
                say("CONDITIONS OF AN UNUSUAL KIND", at); condition({0, false}, {0, false}, ~0u, 0, false); continue; }
            if (p) { if (t == 0) return true; say("SEARCHES AND SUMS OVER MEMORY", at); if (t > 3) return false; pc += 8 * (v & 0xFF); continue; }
            if (t == 0) inside = 0; else { const int m = int(w & 31); inside = inside > m ? inside - m : 0; if (w >> 20 & 1) inside++; }
            if (v >> 16) ba = {v & 0xFFFF0000u}; if (v & 0xFFFF) po = {v << 16};
        }
    }
};
}

// Looks like instructions, and goes back at its end: a table does neither
static bool instructions(const vector<uint8_t>& b) {
    const size_t n = b.size() / 4; size_t good = 0; bool back = false;
    for (size_t k = 0; k < n; k++) { const u32 w = game::be32(&b[4 * k]), op = w >> 26; back |= w == 0x4E800020u || w == 0x4E800420u; good += (op >= 7 && op <= 55 && op != 9 && op != 22 && op != 30 && !(op == 17)) || op == 59 || op == 63 || op == 56 || op == 60; }
    return back && good * 10 >= n * 9;
}
// The way into the list's program, which on a Wii lies at 800018A8: it keeps the registers, and lets ours (ps3/src/codes.cpp)
// walk the list from one piece of code in it to the next. Then what stands at the end of the two functions it is hung on, one
// for the time until the game's first screen has gone and one from then on (as Hooktype.asm in the list asks): a look at 80497ED0.
constexpr u32 WAY_IN = 0x800018A8u, FROM_SOUND = 0x80001934u, FROM_PICTURE = 0x80001948u;
constexpr u32 PROGRAM[] = {0x9421FF00, 0x90010090, 0x7C0802A6, 0x90010104, 0x7C000026, 0x90010094, 0x7C0902A6, 0x90010098, 0x7C0102A6, 0x9001009C, 0xBC610010, 0x48000059, 0x7D2F4B78, 0x7D705B78, 0x3FE08000, 0x2C050000, 0x41820014,
    0x7DE803A6, 0x4E800021, 0x4800003D, 0x4BFFFFE0, 0x8001009C, 0x7C0103A6, 0x80010098, 0x7C0903A6, 0x80010094, 0x7C0FF120, 0x80010104, 0x7C0803A6, 0x80010090, 0xB8610010, 0x38210100, 0x4E800020,
    0x4E800020, 0x4E800020, 0x3D808049, 0x818C7ED0, 0x2C0C0000, 0x4182FF68, 0x4E800020, 0x3D808049, 0x818C7ED0, 0x2C0C0001, 0x4182FF54, 0x4E800020};
// pokes: "address:value[:only if it holds this],...": what a pack's gc.txt has changed besides
bool Lift::pokes(const char* text) {  // (the modules are in their homes by now)
    unsigned a, v, was; int n;
    for (const char* p = text; *p; p += n + (p[n] == ',')) {
        n = 0; const int k = sscanf(p, "%x:%x%n", &a, &v, &n); if (k != 2 || a < game::MEM1 || a - game::MEM1 + 4 > mem.size() || (a & 3)) return false;
        u32 now = game::be32(&mem[a - game::MEM1]); int m = 0; if (p[n] == ':') { if (sscanf(p + n, ":%x%n", &was, &m) != 1) return false; n += m; if (now != was) { printf("%08X holds %08X, not %08X: left as it is\n", a, now, was); continue; } }
        game::put32(&mem[a - game::MEM1], v);
    }
    return true;
}
bool Lift::codes(const vector<CodeList>& lists) {
    auto piece = [&](u32 from, u32 to) { if (im.codes == int(sizeof im.code / sizeof *im.code)) { fprintf(stderr, "too many pieces of code\n"); return false; } im.code[im.codes++] = {from, to}; return true; };
    vector<game::Range> all; std::map<u32, u32> put; vector<std::pair<u32, vector<uint8_t>>> rest; std::set<u32> kept;
    for (auto& c : lists) {
        const auto& gct = c.gct; const u32 list = c.from;
        if (gct.size() < 16 || gct.size() > c.to - c.from || game::be32(&gct[0]) != 0x00D0C0DEu || game::be32(&gct[4]) != 0x00D0C0DEu) { fprintf(stderr, "not a code list, or too long\n"); return false; }
        memcpy(&mem[list - game::MEM1], gct.data(), gct.size());
        Walk w{*this, list, u32(gct.size())}; w.put = put; if (!w.walk()) { fprintf(stderr, "the code list is broken\n"); return false; }
        put = w.put; put.insert({0, 0}); kept.insert(w.kept.begin(), w.kept.end());
        for (auto& r : w.bodies) { if (!piece(r.from, r.to)) return false; all.push_back(r); }
        for (u32 a : w.small) { if (!piece(a, a + 4)) return false; all.push_back({a, a + 4}); laid.push_back({a, a + 4}); entries.insert(a); }
        for (auto& e : w.away) if (!instructions(e.second)) rest.push_back(e); else {
            const u32 to = (e.first + u32(e.second.size())) & ~3u; bool twice = false; for (auto& r : laid) twice |= e.first < r.to && to > r.from; if (twice) { printf("LAID TWICE: %08X\n", e.first); continue; }
            memcpy(&mem[e.first - game::MEM1], e.second.data(), e.second.size()); if (!piece(e.first, to)) return false; all.push_back({e.first, to}); laid.push_back({e.first, to}); entries.insert(e.first); w.n["pieces of code laid into memory"]++; }
        printf("a code list of %zu lines at %08X\n", gct.size() / 8 - 1, list);
        for (auto& e : w.n) { printf("%8d %s", e.second, e.first.c_str()); if (e.first[0] >= 'A' && e.first[0] <= 'Z') for (size_t k = 0; k < w.where[e.first].size() && k < (getenv("LIFT_CODES_ALL") ? 4000 : 8); k++) printf(" %08X", w.where[e.first][k]); puts(""); }
    }
    // functions in the lists that are only reached by their address: from a table, or put together in a register
    { auto is = [&](u32 a) { for (int k = 0; k < im.codes; k++) if (a >= im.code[k].from && a < im.code[k].to) return true; return false; }; auto in = [&](u32 a) { for (auto& c : lists) if (a >= c.from && a < c.from + c.gct.size()) return true; return false; };
      auto word = [&](u32 a) { return game::be32(&mem[a - game::MEM1]); }; std::set<u32> done; int n = 0;
      for (bool more = true; more;) { more = false; std::set<u32> look = kept;
        for (auto& c : lists) for (u32 a = c.from; a + 4 <= c.from + c.gct.size(); a += 4) { const u32 v = word(a); if (!(v & 3) && in(v)) look.insert(v); }
        for (size_t r = 0; r < all.size(); r++) for (u32 a = all[r].from + 4; a < all[r].to; a += 4) { const u32 w = word(a); if (w >> 26 != 24 && w >> 26 != 14) continue; const u32 s = w >> 26 == 24 ? w >> 21 & 31 : w >> 16 & 31;
            for (u32 q = a - 4; q >= all[r].from && q + 64 > a; q -= 4) { const u32 p = word(q); if (p >> 26 == 15 && (p >> 21 & 31) == s && !(p >> 16 & 31)) { const u32 v = w >> 26 == 24 ? p << 16 | (w & 0xFFFF) : (p << 16) + u32(int32_t(int16_t(w))); if (!(v & 3) && in(v)) look.insert(v); break; } } }
        for (u32 v : look) { if (!in(v) || is(v) || !done.insert(v).second) continue; u32 end = 0;
            for (u32 a = v; in(a) && !is(a) && a < v + 0x2000; a += 4) { const u32 w = word(a), op = w >> 26; if (op < 7 || op == 9 || op == 22 || op == 30 || op == 57 || op == 58 || op == 61 || op == 62) { if (w >> 26 != 4) break; } if (w == 0x4E800020u || w == 0x4E800420u || (op == 18 && !(w & 1))) end = a + 4; }
            if (!end || end < v + 8) continue; if (!piece(v, end)) return false; all.push_back({v, end}); entries.insert(v); more = true; printf("%s%08X-%08X", n++ ? " " : "functions reached by their address: ", v, end); } }
      if (n) puts(""); }
    // what does not go back by itself, but is jumped to
    { std::set<u32> to; for (int k = 0; k < im.codes; k++) for (u32 a = im.code[k].from; a < im.code[k].to; a += 4) { const u32 v = game::be32(&mem[a - game::MEM1]); if (v >> 26 == 18) to.insert(game::branch(a, v)); }
      for (auto& e : rest) { const u32 end = (e.first + u32(e.second.size())) & ~3u; auto t = to.lower_bound(e.first); if (t == to.end() || *t >= end || e.second.size() < 8) continue; memcpy(&mem[e.first - game::MEM1], e.second.data(), e.second.size()); if (!piece(e.first, end)) return false; all.push_back({e.first, end}); laid.push_back({e.first, end}); entries.insert(e.first); printf("a piece that is jumped to: %08X, %zu bytes\n", e.first, e.second.size()); } }
    this->lists = all;
    // the way in, and the places it is hung on
    for (size_t k = 0; k < sizeof PROGRAM / 4; k++) game::put32(&mem[WAY_IN + 4 * k - game::MEM1], PROGRAM[k]);
    if (!piece(WAY_IN, WAY_IN + sizeof PROGRAM)) return false; entries.insert(WAY_IN); laid.push_back({WAY_IN, WAY_IN + sizeof PROGRAM});
    game::put32(&mem[0x80200984u - game::MEM1], 0x48000000u | ((FROM_SOUND - 0x80200984u) & 0x03FFFFFCu)); game::put32(&mem[0x801E9A2Cu - game::MEM1], 0x48000000u | ((FROM_PICTURE - 0x801E9A2Cu) & 0x03FFFFFCu));
    // A table right behind a call: `bl over; .long ...; over: mflr r5`. Converted code goes back to an address of the PS3's, so
    // the call becomes a jump, and the register is given the address the table has on a Wii.
    // The same with the table further on (the register is read some instructions later); with nothing between, to jump into a
    // row of instructions by number; and `bl x; mflr` with a blrl at x, which gives the address behind that.
    auto word = [&](u32 a) { return game::be32(&mem[a - game::MEM1]); }; int n = 0;
    for (auto& r : all) for (u32 a = r.from; a < r.to; a += 4) {
        const u32 w = word(a), t = game::branch(a, w); if (w >> 26 != 18 || !(w & 1) || t <= a || t >= r.to) continue;
        auto reads = [&](u32 q) { return (word(q) & 0xFC1FFFFFu) == 0x7C0802A6u; };
        if (word(t) == 0x4E800021u && reads(a + 4)) { game::put32(&mem[a - game::MEM1], 0x60000000u); tables[a + 4] = t + 4; n++; printf("%s%08X", n == 1 ? "tables behind a call:" : " ", a); continue; }
        u32 m = t; while (m < r.to && m < t + 48 && !reads(m) && !(word(m) >> 26 == 18) && word(m) >> 26 != 19) m += 4;
        if (m >= r.to || !reads(m)) continue;
        const u32 reg = word(m) >> 21 & 31; bool back = false, jumps = false; for (u32 q = r.from; q < r.to; q += 4) back |= word(q) == (0x7C0803A6u | reg << 21);
        for (u32 q = m; q < r.to && q < m + 32; q += 4) jumps |= word(q) == 0x4E800420u;
        if (back || (t == a + 4 && !jumps)) continue;
        game::put32(&mem[a - game::MEM1], w & ~1u); tables[m] = a + 4; n++; printf("%s%08X", n == 1 ? "tables behind a call:" : " ", a);
        if (t == a + 4) for (u32 q = m; q < r.to; q += 4) entries.insert(q);
        for (u32 q = a + 4; q < t; q += 4) { const u32 v = word(q); for (auto& x : all) if (v >= x.from && v < x.to && !(v & 3)) entries.insert(v); }
    }
    if (n) puts("");
    auto code = [&](u32 a) { for (int k = 0; k < im.codes; k++) if (a >= im.code[k].from && a < im.code[k].to) return true; return false; };
    // addresses of code: put together by lis and ori in the lists' code, in what the lists write into memory, and in plug-ins
    vector<game::Range> every = all; for (int k = 0; k < im.codes; k++) every.push_back({im.code[k].from, im.code[k].to});
    for (auto& r : every) for (u32 a = r.from; a < r.to; a += 4) { const u32 w = word(a); if (w >> 26 != 24) continue; const u32 s = w >> 21 & 31;
        for (u32 q = a - 4; q >= r.from && q + 64 > a; q -= 4) { const u32 p = word(q); if (p >> 26 == 15 && (p >> 21 & 31) == s && !(p >> 16 & 31)) { const u32 v = p << 16 | (w & 0xFFFF); if (!(v & 3) && code(v)) entries.insert(v); break; } } }
    // text in a gap of the game's code, which the lists' code names by its address
    auto text = [&](u32 a) { u32 n = 0; for (; n < 64; n++) { const uint8_t c = mem[a + n - game::MEM1]; if (!c) break; if (c < 32 || c > 126) return false; } return n >= 3 && n < 64; };
    for (auto& r : all) for (u32 a = r.from + 4; a < r.to; a += 4) { const u32 w = word(a), p = word(a - 4); if (w >> 26 != 24 || p >> 26 != 15 || p >> 16 & 31 || (p >> 21 & 31) != (w >> 21 & 31)) continue;
        const u32 v = p << 16 | (w & 0xFFFF); if (!(v & 3) && v < 0x81800000u && code(v) && text(v)) numbers.insert(v); }
    // words among the game's code that the lists' code loads or stores at an address known here
    // (what a register holds goes along with a jump further down: the other way there may have used it up)
    for (size_t e = 0; e < every.size(); e++) { const game::Range r = every[e]; const bool lists = e < all.size(); std::map<u32, u32> reg; std::map<u32, std::map<u32, u32>> along;  // behind the lists' pieces: all code, modules too, for the jumps
      for (u32 a = r.from; a < r.to; a += 4) { const u32 w = word(a), op = w >> 26, d = w >> 21 & 31, s = w >> 16 & 31, low = u32(int32_t(int16_t(w)));
        if (auto j = along.find(a); j != along.end()) { if (a > r.from && word(a - 4) >> 26 == 18 && !(word(a - 4) & 1)) reg = j->second; else reg.insert(j->second.begin(), j->second.end()); along.erase(j); }
        if ((op == 16 || op == 18) && !(w & 3)) { const u32 t = a + (op == 16 ? low & ~3u : u32(int32_t(w << 6) >> 6 & ~3)); if (t > a && t < a + 512 && t < r.to) along[t].insert(reg.begin(), reg.end()); }
        auto of = reg.find(s);
        if (op == 15 && !s) { reg[d] = w << 16; continue; }
        if (op == 14 && s && of != reg.end()) { reg[d] = of->second + low; continue; }
        if (op == 24) { auto o = reg.find(d); if (o != reg.end()) reg[s] = o->second | (w & 0xFFFF); else reg.erase(s); continue; }
        // a jump to an address made in more than one step (lis, ori, then ori or addi of a distance): that place is reached from elsewhere
        if (op == 31 && ((w & 0xFC1FFFFFu) == 0x7C0903A6u || (w & 0xFC1FFFFFu) == 0x7C0803A6u)) { auto o = reg.find(d); if (o != reg.end() && !(o->second & 3) && code(o->second) && entries.insert(o->second).second) printf("reached by an address made in steps: %08X from %08X\n", o->second, a); continue; }
        if (op >= 32 && op < 56) { if (of != reg.end()) { const u32 v = of->second + low; if (lists && v < 0x81800000u && code(v)) numbers.insert(v & ~3u); if (op & 1 && op != 47) reg.erase(s); } if (op < 36 || (op >= 40 && op < 44)) reg.erase(d); continue; }
        if (op == 18 && w & 1) { for (u32 q = 0; q < 13; q++) reg.erase(q); continue; }
        if (op == 14 || op == 7 || op == 8 || op == 12 || op == 13) reg.erase(d); else if (op == 31 || op == 20 || op == 21 || op == 23 || (op >= 25 && op < 30)) { reg.erase(d); reg.erase(s); } } }
    if (!numbers.empty()) { printf("numbers kept among the code:"); for (u32 v : numbers) printf(" %08X", v); puts(""); }
    // who has called: a piece may compare the way back with the address after some call. Ours leads back to the PS3's code
    for (auto& r : all) for (u32 a = r.from; a < r.to; a += 4) {
        const u32 w = word(a), s = w >> 21 & 31; if (w >> 26 != 24 || (w >> 16 & 31) != s || a == r.from) continue; const u32 p = word(a - 4), v = p << 16 | (w & 0xFFFF); if (p >> 26 != 15 || (p >> 21 & 31) != s || (p >> 16 & 31) || (v & 3) || !code(v) || !code(v - 4)) continue;
        const u32 before = word(v - 4); if (!(before >> 26 == 18 && before & 1) && before != 0x4E800421u) continue;
        for (u32 q = a + 4; q < r.to && q < a + 48; q += 4) { const u32 c = word(q); if (c == (0x7C0903A6u | s << 21)) break; if (c >> 26 == 31 && ((c >> 1 & 0x3FF) == 0 || (c >> 1 & 0x3FF) == 32) && ((c >> 16 & 31) == s || (c >> 11 & 31) == s)) { callers[a - 4] = callers[a] = v; printf("asks whether the call before %08X has led there: %08X\n", v, a); break; } }
    }
    for (auto& c : lists) for (u32 a = c.from; a + 4 <= c.from + c.gct.size(); a += 4) { const u32 v = word(a); if (!(v & 3) && v >= game::MEM1 + 0x4000 && v < game::IMAGE_END && code(v)) entries.insert(v); }
    if (const char* f = getenv("LIFT_CHANGED")) if (FILE* o = fopen(f, "w")) { for (auto& e : put) if (e.first) fprintf(o, "%08X %08X\n", e.first, e.second); fclose(o); }
    return true;
}
// Plugins that patch the game while it runs: their code is converted like any module's, but what they would write
// into the game's code has to be there before. One line each, places as in the plugin's own calls (from the start of the
// module's code; module 0: an address):  after|instead|keep <module> <place> <plugin> <function>,  off|given <core> <function>.
// after: the instruction there, then the function with all registers kept; instead: a jump to it; keep: the same, and the
// plugin is told where the old way goes on. off: a function of the core that has nothing left to do; given: the one that tells.
// word <module> <place> <value>: an instruction the plug-in puts there when it starts.
bool Lift::plugins(const string& text) {
    u32 AT = 0x80002000u, END = 0x80002C00u; u32 to = AT; vector<std::pair<u32, u32>> kept, told; u32 starts = 0; u32 tells = 0; int n = 0;  // where a Wii has the rest of the list's program
    auto word = [&](u32 a) -> u32 { return game::be32(&mem[a - game::MEM1]); }; auto set = [&](u32 a, u32 v) { game::put32(&mem[a - game::MEM1], v); }; auto add = [&](u32 v) { set(to, v); to += 4; };
    auto finish = [&] { if (im.codes == int(sizeof im.code / sizeof *im.code)) return false; im.code[im.codes++] = {AT, to}; laid.push_back({AT, to}); entries.insert(AT); printf("%d places where plugins come in, %u bytes at %08X\n", n, to - AT, AT); return true; };
    auto b = [](u32 from, u32 a, u32 link = 0) { return 0x48000000u | ((a - from) & 0x03FFFFFCu) | link; };
    auto place = [&](unsigned id, u32 off) -> u32 { if (!id) return off; for (auto& m : modules) if (m.id == id) for (u32 k = 1; k < m.sections; k++) if (m.at[k] & 1) return (m.at[k] & ~1u) + off; return 0; };
    std::istringstream in(text); string line, kind;
    while (std::getline(in, line)) {
        std::istringstream l(line); unsigned id, by; u32 off, f; if (!(l >> kind >> std::dec >> id >> std::hex >> off)) continue;
        // "room": from here on the pieces lie elsewhere; its first word leads to what "start" makes: it runs a plug-in's first function with
        // a loader that does nothing, as the hooks are in already, then tells the plug-in where the functions are that it keeps
        if (kind == "room") { if (!finish()) return false; AT = to = off; END = off + 0x2000; starts = to; to += 4; continue; }
        const u32 a = place(id, off); if (!a || to + 0x100 > END) { fprintf(stderr, "plugins: %s\n", line.c_str()); return false; }
        if (kind == "off") { set(a, 0x4E800020u); continue; } if (kind == "given") { tells = a; continue; }
        if (kind == "start") {
            if (!starts || (word(a) >> 26 != 37 && word(a) != 0x7C0802A6u)) { fprintf(stderr, "plugins: %s\n", line.c_str()); return false; }
            for (auto& m : modules) if (m.id == id) asks = {m.image, m.image + m.fixed};
            // It takes only what lies in a Wii's memory for an address, and looks for things in the modules, whose homes here lie
            // above that: its limit, 81800000, becomes ours. As compiled: the address without its low 23 bits, or its distance
            int limits = 0; const u32 more = game::IMAGE_END - game::HOMES;
            for (auto& m : modules) if (m.id == id) for (u32 k = 1; k < m.sections; k++) if (m.at[k] & 1) {
                u32 e = m.image + m.fixed; for (u32 j = 1; j < m.sections; j++) if ((m.at[j] & ~1u) > m.at[k]) e = std::min(e, m.at[j] & ~1u);
                for (u32 q = m.at[k] & ~1u; q < e; q += 4) {
                const u32 w = word(q);
                if (w >> 26 == 10 && ((w & 0xFFFF) == 258 || (w & 0xFFFF) == 259)) { set(q, w + (more >> 23)); limits++; }
                else if ((w & 0xFC1F0000u) == 0x3C000000u && ((w & 0xFFFF) == 0x817F || (w & 0xFFFF) == 0x017F)) { set(q, w + (more >> 16)); limits++; }
            } }
            fprintf(stderr, "plugins: %d limits of the memory moved\n", limits);
            const u32 nothing = to; add(0x38600000u); add(0x4E800020u); entries.insert(nothing); entries.insert(a); entries.insert(starts); set(starts, b(starts, to));
            const u32 table = END; auto hi = [](u32 v) { return (v + 0x8000) >> 16; };  // the loader's table lies behind the room
            for (u32 v : {0x7C0802A6u, 0x9421FFF0u, 0x90010014u, 0x3C600000u | hi(table), 0x38630000u | (table & 0xFFFF), 0x38830010u, 0x90830000u, 0x3CA00000u | hi(nothing), 0x38A50000u | (nothing & 0xFFFF)}) add(v);
            for (int k = 0; k < 16; k++) add(0x90A40000u | 4 * k);
            add(b(to, a, 1));
            for (auto& k : told) for (u32 v : {0x3C600000u | hi(k.first), 0x3C800000u | hi(k.second), 0x38840000u | (k.second & 0xFFFF), 0x90830000u | (k.first & 0xFFFF)}) add(v);
            for (u32 v : {0x80010014u, 0x7C0803A6u, 0x38210010u, 0x4E800020u}) add(v);
            continue;
        }
        if (kind == "word") { u32 v; if (!(l >> std::hex >> v)) return false; set(a, v); continue; }
        if (!(l >> std::dec >> by >> std::hex >> f) || !(f = place(by, f))) { fprintf(stderr, "plugins: %s\n", line.c_str()); return false; }
        const u32 was = word(a); entries.insert(f); n++;
        if (was >> 26 == 18 || was >> 26 == 16) { if (kind != "instead") { fprintf(stderr, "plugins: a jump at %08x\n", a); return false; } }
        if (kind == "instead") { set(a, b(a, f)); continue; }
        if (kind == "keep") { u32 where; if (l >> std::hex >> where) told.push_back({place(by, where), to}); else kept.push_back({f, to}); entries.insert(to); add(was); add(b(to, a + 4)); set(a, b(a, f)); continue; }
        set(a, b(a, to)); add(was);
        const u32 hi = (f + 0x8000) >> 16;
        for (u32 v : {0x9421FF70u, 0x90010008u, 0xBC61000Cu, 0x7C0802A6u, 0x90010094u, 0x7D800026u, 0x91810084u, 0x3D800000u | hi, 0x818C0000u | (f & 0xFFFF), 0x2C0C0000u, 0x41820010u, 0x81810030u}) add(v);  // nothing there yet: the plugin has not been read
        add(b(to, f, 1)); add(0x60000000u);
        if (unsigned more; l >> std::dec >> more >> std::hex >> f) { if (!(f = place(more, f))) return false; entries.insert(f); add(0x7FC3F378u); add(b(to, f, 1)); }  // another one there, which gets the game's r30
        for (u32 v : {0x81810084u, 0x7D8FF120u, 0x80010094u, 0x7C0803A6u, 0x80010008u, 0xB861000Cu, 0x38210090u}) add(v);
        add(b(to, a + 4));
    }
    if (tells) { set(tells, b(tells, to)); add(0x2C050000u); add(0x4D820020u); for (auto& k : kept) { add(0x3CE00000u | k.first >> 16); add(0x60E70000u | (k.first & 0xFFFF)); add(0x7C072040u); add(0x40820010u); add(0x3C000000u | k.second >> 16); add(0x60000000u | (k.second & 0xFFFF)); add(0x90050000u); } add(0x4E800020u); }
    return finish();
}
