#include <sstream>
// The game's code for the PS3's processor.
//
// Both consoles speak PowerPC, so most instructions stay as they are. What has to change:
//  - The PS3 calculates addresses with 64 bits. A register used as an address must have its top half clear. Clearing it
//    changes nothing for the game, which only ever looks at the lower half, so it is done once and remembered.
//  - Results are compared with zero, and carries are counted, on 64 bits.
//  - Floats come in pairs on the Wii; the second halves live in the shared block (ctx::PS1).
//  - Jumps through a register: a table as far behind the game's code as WHERE says (game_image.h) holds, for each instruction, where it is now.
//    The code's own place in memory holds what a Wii has there, for whatever reads it.
//  - r2 is free: what the game reached with it is as near to r13. It is our one spare register.
#include "lift.h"
#include "estimate.inc"
#include <algorithm>
#include <filesystem>
#include <functional>
#include "../ppu.h"
#include "usual.h"
#include "ahead.h"
#include "soon.h"
#include "chains.h"
#include "../../ps3/src/pul.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using namespace std;
typedef uint32_t u32;

static vector<uint8_t> rd(const string& p) { vector<uint8_t> b; FILE* f = fopen(p.c_str(), "rb"); if (!f) return b; fseek(f, 0, 2); b.resize(ftell(f)); rewind(f); if (fread(b.data(), 1, b.size(), f) != b.size()) b.clear(); fclose(f); return b; }

bool Lift::load(const string& disc) {
    mem.assign(game::IMAGE_END - game::MEM1, 0); im.mem = mem.data(); im.user = this;
    im.pointer = [](void* u, u32, u32 v) { if (!(v & 3)) ((Lift*)u)->entries.insert(v); };
    auto dol = rd(disc + "/sys/main.dol"); vector<vector<uint8_t>> files; vector<string> names; error_code e;
    // LIFT_MODULES=<folder>: a pack's own modules; those of a name on the disc stand in for it
    map<string, string> found; const char* pack = getenv("LIFT_MODULES");
    for (const string& d : {disc + "/files/rel", string(pack ? pack : "")}) if (!d.empty()) for (auto& f : filesystem::directory_iterator(d, e)) if (f.path().extension() == ".rel") { string n = f.path().stem().string(); if (pack) for (char& c : n) c = char(tolower(c)); found[n] = f.path().string(); }
    for (auto& f : found) names.push_back(f.first);
    modules.resize(names.size());
    if (names.empty() || names.size() > size_t(game::MODULES)) { fprintf(stderr, "%zu modules in files/module\n", names.size()); return false; }
    map<string, const vector<uint8_t>*> by; files.reserve(names.size());
    for (size_t i = 0; i < names.size(); i++) {
        files.push_back(rd(found[names[i]])); if (names[i].size() >= sizeof modules[i].name) names[i].resize(sizeof modules[i].name - 1);
        if (!game::describe(modules[i], names[i].c_str(), files[i].data(), files[i].size())) { fprintf(stderr, "%s.rel is not as expected\n", names[i].c_str()); return false; }
        if (!by.insert({names[i], &files[i]}).second) { fprintf(stderr, "%s: two of that name\n", names[i].c_str()); return false; }
    }
    if (!game::give_homes(modules.data(), int(modules.size()))) { fprintf(stderr, "no room for the modules\n"); return false; }
    if (!game::load_dol(im, dol.data(), dol.size())) { fprintf(stderr, "%s\n", im.error); return false; }
    for (auto& m : modules) {
        const auto& f = *by[m.name];
        if (!game::link(im, modules.data(), int(modules.size()), m, {f.data(), f.size()})) { fprintf(stderr, "%s: %s\n", m.name, im.error); return false; }
        for (uint32_t k = 1; k < m.sections; k++) if (m.at[k] & 1) { if (im.codes == sizeof im.code / sizeof *im.code) { fprintf(stderr, "too many pieces of code\n"); return false; } const uint32_t at = m.at[k] & ~1u; im.code[im.codes++] = {at, at + game::be32(&f[game::be32(&f[0x10]) + 8 * k + 4])}; }
        if (m.bss_size) im.bss[im.bsses++] = {m.bss, m.bss + m.bss_size};
        // entered from outside: what it runs first and last, and where calls to what is not there go
        for (int k = 0; k < 3; k++) if (const uint8_t sec = f[0x30 + k]) entries.insert((m.at[sec] & ~1u) + game::be32(&f[0x34 + 4 * k]));
    }
    // LIFT_PUL=<Code.pul>: a Pulsar pack's code, for the US version 
    if (const char* name = getenv("LIFT_PUL")) {
        const auto d = rd(name); pul::Part p; if (!pul::find(d.data(), d.size(), 1, p)) { fprintf(stderr, "%s has no code for the US version\n", name); return false; }
        if (pul::BASE + p.code + p.bss > pul::LAST) { fprintf(stderr, "no room for the pack's code: %u bytes\n", p.code + p.bss); return false; }
        memcpy(&mem[pul::BASE - game::MEM1], p.at + 0x20, p.code); const u32 text = pul::BASE + p.first;   // its functions come first, up to the list of those that run at the start
        auto isCode = [&](u32 a) { for (int k = 0; k < im.codes; k++) if (a >= im.code[k].from && a < im.code[k].to) return true; return a >= pul::BASE && a < text; };
        int code = 0, data = 0, own = 0, wrong = 0, halves = 0;
        const bool read = pul::changes(p, pul::BASE, 0x8050BF60u, 3, [&](u32 a, int n, u32 v, bool pointer) {
            if (a < game::MEM1 || a > game::IMAGE_END - n) { wrong++; return; } uint8_t* to = &mem[a - game::MEM1];
            if (n == 4 && (a < pul::BASE || a >= pul::LAST) && isCode(a)) { const auto calls = [](u32 w) { return w & 1 && (w >> 26 == 18 || w >> 26 == 16 || w >> 26 == 19); }; if (calls(v) && !calls(game::be32(to))) laidCalls.insert(a); else laidCalls.erase(a); }
            if (n == 4) game::put32(to, v); else if (n == 2) game::put16(to, v); else *to = uint8_t(v);
            if (pointer && !(v & 3) && isCode(v)) entries.insert(v); if (a >= pul::BASE && a < pul::LAST) own++; else if (isCode(a)) { code++; halves += n != 4; } else data++;
        }, [&](u32 a, int n) -> u32 { if (a < game::MEM1 || a > game::IMAGE_END - 4) return 0; const uint8_t* q = &mem[a - game::MEM1]; return n == 4 ? game::be32(q) : n == 2 ? game::be16(q) : *q; });
        if (!read) { fprintf(stderr, "%s: its changes are not understood\n", name); return false; }
        const auto is = [&](u32 a) { return game::be32(&mem[a - game::MEM1]); };
        if (const u32 o = pul::notice(&mem[pul::BASE - game::MEM1], p.first); o != ~0u) { if (is(pul::NOTICE) != pul::NOTICE_IS) { fprintf(stderr, "the notice about ages lies elsewhere\n"); return false; } game::put32(&mem[pul::BASE - game::MEM1 + o], 0x60000000u); game::put32(&mem[pul::NOTICE - game::MEM1], pul::NOTICE_GONE); puts("the pack leaves out the notice about ages"); }
        looks = {pul::BASE, text};
        for (u32 a : {pul::ROOM.in, pul::START.in}) if (is(a) != pul::WAY_IN_IS) { fprintf(stderr, "%08x is not the end of a function\n", a); return false; }
        { bool free = true; pul::starters(p, [&](u32 a, u32) { free &= !is(a) || a == pul::ROOM.in || a == pul::START.in; }); if (!free) { fprintf(stderr, "something is where the pack's starters go\n"); return false; } }
        pul::starters(p, [&](u32 a, u32 v) { game::put32(&mem[a - game::MEM1], v); }); for (u32 a : {pul::ROOM.to, pul::START.to, pul::COMES}) entries.insert(a);
        // it goes back into the middle of the game's functions by way of numbers it puts together itself: every one of those that is a place in the code
        { u32 half[32] = {}; bool has[32] = {}; std::set<u32> seen; const size_t was = entries.size();
          for (u32 a = pul::BASE; a < text; a += 4) { const u32 w = is(a), op = w >> 26, d = w >> 21 & 31, x = w >> 16 & 31;
              if (op == 15) { has[d] = !x; half[d] = w << 16; continue; }
              if ((op == 14 && has[x]) || (op == 24 && has[d])) { const u32 v = op == 14 ? half[x] + int16_t(w) : half[d] | (w & 0xFFFF); if (!(v & 3) && isCode(v)) { entries.insert(v); seen.insert(v); } } }
          printf("%zu places in the code that it makes the address of, %zu of them new\n", seen.size(), entries.size() - was); }
        // Some of its hooks go back to another place than the one they were called from: the return register gets a place in the game's
        // code that they put together, or the one they were called from and some more. What a call leaves there is ours, not the
        // game's, so these get the game's (each has one caller only) and the way back is looked up as every other jump.
        const auto waysBack = [&](u32 lo, u32 hi) { std::map<u32, std::vector<u32>> from; for (int k = 0; k < im.codes; k++) for (u32 a = im.code[k].from; a < im.code[k].to; a += 4) { const u32 w = is(a); if ((w & 0xFC000003u) == 0x48000001u) from[a + (int32_t(w << 6) >> 6 & ~3)].push_back(a); }
          for (u32 a = lo; a < hi; a += 4) { const u32 w = is(a); if ((w & 0xFC1FFFFFu) == 0x48000001u) from[a + (int32_t(w << 6) >> 6 & ~3)].push_back(a); }
          int sites = 0;
          for (u32 a = lo; a < hi; a += 4) { const bool ctr = (is(a) & 0xFC1FFFFFu) == 0x7C0903A6u; if ((is(a) & 0xFC1FFFFFu) != 0x7C0803A6u && !ctr) continue;  // mtlr (mtctr: a jump past where it was called)
              const u32 r = is(a) >> 21 & 31; int32_t more = 0; bool own = false;
              for (u32 b = a - 4; b > a - 64 && b >= lo; b -= 4) { const u32 w = is(b), op = w >> 26, d = w >> 21 & 31, x = w >> 16 & 31;
                  if (op == 14 && d == r && x == r && r) { more = int16_t(w); own = true; continue; }
                  if (ctr && !own) break;
                  if (op == 24 && x == r && own == false) { if (d != r) break; backs.insert(a); sites++; break; }
                  const bool was = (w & 0xFC1FFFFFu) == 0x7C0802A6u && d == r, kept = op == 32 && d == r && x == 1;
                  if (was || kept) { if (!own) break;
                      u32 f = b; while (f > lo && b - f < 512 && !from.count(f)) f -= 4;
                      if (!from.count(f) || from[f].size() != 1) { fprintf(stderr, "%08x: it goes back to elsewhere, and is called from %zu places\n", a, from.count(f) ? from[f].size() : 0); return false; }
                      const u32 to = from[f][0] + 4; came[b] = to; entries.insert(to); entries.insert(to + more); if (!ctr) backs.insert(a); sites++; break; }
                  if (ctr && (op == 15 || op == 32) && d == r) break;
                  if ((op == 15 || op == 32) && d == r) { if (op == 15 && own) { backs.insert(a); sites++; } break; } } }
          printf("%d ways back that it puts together itself\n", sites); return true; }; if (!waysBack(pul::BASE, text)) return false;
        // And a function of its own asks which of its callers it was called from: it holds the return register against a place in the
        // game's code (the skins that players take into a race are given out in one of four cases only). What is in there is ours. So
        // each of its callers comes by way of a few instructions that say the game's place in r12, and that is what it looks at.
        { std::map<u32, std::vector<u32>> from; for (int k = 0; k < im.codes; k++) for (u32 a = im.code[k].from; a < im.code[k].to; a += 4) { const u32 w = is(a); if ((w & 0xFC000003u) == 0x48000001u) from[a + (int32_t(w << 6) >> 6 & ~3)].push_back(a); }
          for (u32 a = pul::BASE; a < text; a += 4) { const u32 w = is(a); if ((w & 0xFC000003u) == 0x48000001u) from[a + (int32_t(w << 6) >> 6 & ~3)].push_back(a); }
          int asks = 0; u32 way = pul::CALLERS;
          for (u32 a = pul::BASE; a < text; a += 4) { if ((is(a) & 0xFC1FFFFFu) != 0x7C0802A6u) continue; const u32 r = is(a) >> 21 & 31; if (r < 14) continue;  // one it keeps through calls
              bool compared = false; u32 at = a + 4;
              for (; at < a + 0x400 && at < text && is(at) != 0x4E800020u; at += 4) { const u32 w = is(at), op = w >> 26, d = w >> 21 & 31, x = w >> 16 & 31, y = w >> 11 & 31;
                  if (op == 31 && ((w >> 1 & 0x3FF) == 32 || !(w >> 1 & 0x3FF)) && (x == r || y == r)) { compared = true; break; }
                  if (((op == 14 || op == 15 || (op >= 32 && op < 36) || (op >= 40 && op < 44)) && d == r) || (op == 31 && (w >> 1 & 0x3FF) == 444 && x == r) || (op == 46 && d <= r)) break; }
              if (!compared) continue;
              u32 f = a; while (f > pul::BASE && a - f < 256 && !from.count(f)) f -= 4;
              bool good = from.count(f); for (u32 b = f; b < a; b += 4) { const u32 w = is(b), op = w >> 26; good &= op != 16 && op != 18 && op != 19 && ((w >> 21 & 31) != 12 || op == 36 || op == 37) && ((w >> 16 & 31) != 12); }
              if (!good) { fprintf(stderr, "%08x: it asks where it was called from, and its callers are not understood\n", a); return false; }
              for (u32 c : from[f]) { const u32 to = c + 4, code[] = {0x3D800000u | to >> 16, 0x618C0000u | (to & 0xFFFF), 0x48000000u | ((f - way - 8) & 0x03FFFFFCu)};
                  for (u32 v : code) { if (is(way)) { fprintf(stderr, "something is where the ways for callers go\n"); return false; } game::put32(&mem[way - game::MEM1], v); way += 4; }
                  game::put32(&mem[c - game::MEM1], 0x48000001u | ((way - 12 - c) & 0x03FFFFFCu)); entries.insert(way - 12); }
              game::put32(&mem[a - game::MEM1], 0x7D806378u | r << 16); asks++; printf("%08x asks at %08x which of its %zu callers it was\n", f, at, from[f].size()); }
          if (asks != 1) printf("%d functions ask who called them\n", asks); }
        for (u32 a = text; a < pul::BASE + p.last; a += 4) entries.insert(game::be32(&mem[a - game::MEM1]));
        if (im.codes >= int(sizeof im.code / sizeof *im.code)) return false; im.code[im.codes++] = {pul::BASE, text}; im.bss[im.bsses++] = {pul::BASE + p.code, pul::BASE + p.code + p.bss};
        printf("the pack: %u bytes, %u of them functions, %u bytes of zeros, %u functions to run at the start; changes: %d to itself, %d to the game's code (%d to half an instruction), %d to its data, %d nowhere\n", p.code, p.first, p.bss, (p.last - p.first) / 4, own, code, halves, data, wrong);
        // LIFT_WFC=<payload>: what a WWFC server sends the pack before it lets it on (wfc-patcher-wii). Nothing can be converted at the
        // time, so it is in the program, at a place of its own, with its changes to the game's code: what those do outside of a
        // race over the network is nothing, or to keep the game from falling over. (Its changes to data wait until it has come.)
        if (const char* file = getenv("LIFT_WFC")) {
            auto w = rd(file); pul::Wfc q; if (!pul::payload(w.data(), w.size(), q)) { fprintf(stderr, "%s is not a payload for this game\n", file); return false; }
            for (const auto& x : pul::WFC_HERE) if (is(x[0]) != x[1]) { fprintf(stderr, "%08x: the pack takes payloads in another way\n", x[0]); return false; }
            if (pul::BASE + p.code > pul::WFC_ROOM || pul::BASE + p.code + p.bss < pul::WFC_AT + pul::WFC_MOST) { fprintf(stderr, "the pack's room for a payload is elsewhere\n"); return false; }
            const u32 B = pul::WFC_AT, lo = B + q.text, hi = B + q.end; pul::settle(w.data(), q); memcpy(&mem[B - game::MEM1], w.data(), w.size());
            const auto put = [&](u32 a, u32 v) { game::put32(&mem[a - game::MEM1], v); }; const auto within = [&](u32 v) { return !(v & 3) && v >= lo && v < hi; };
            put(pul::WFC_HERE[0][0], pul::WFC_HALF); put(pul::WFC_HERE[1][0], 0x48000001u | ((pul::WFC_IN - pul::WFC_HERE[1][0]) & 0x03FFFFFCu));
            bool free = true; pul::wfcStarter(q, [&](u32 a, u32 v) { free &= !is(a); put(a, v); }); if (!free) { fprintf(stderr, "something is where the payload's starter goes\n"); return false; } entries.insert(pul::WFC_IN); entries.insert(pul::WFC_COMES);
            // where it is itself: a call of the next instruction, and what that left read a little later
            int found = 0; for (u32 a = lo; a < hi; a += 4) { const u32 v = is(a); if (v != 0x429F0005u && v != 0x48000005u) continue;
                u32 m = a + 4; while (m < hi && m < a + 64 && (is(m) & 0xFC1FFFFFu) != 0x7C0802A6u) m += 4; if (m >= a + 64) { fprintf(stderr, "%08x: what for?\n", a); return false; } put(a, 0x60000000u); tables[m] = a + 4; found++; }
            int sites = 0, later = 0; const bool ok = pul::patches(w.data(), q, [&](u32 a, int kind, const uint8_t* from, u32 v, u32 n) {
                if (!isCode(a & ~3u)) { if (kind != 6) return false; later++; if (within(v)) entries.insert(v); return true; } sites++;
                if (kind == 0) { for (u32 k = 0; k < n; k++) mem[a + k - game::MEM1] = from[k]; laidCalls.erase(a); return true; }
                const bool link = kind == 3 || kind == 5; if (kind >= 4) { for (int k = 0; k < 3; k++) { put(a, 0x60000000u); a += 4; } } // (they come back behind the four)
                put(a, 0x48000000u | u32(link) | ((v - a) & 0x03FFFFFCu)); if (link) laidCalls.insert(a); entries.insert(v); return true; });
            if (!ok) { fprintf(stderr, "%s: its changes are not understood\n", file); return false; }
            for (u32 a = B + 0x130; a < B + u32(w.size()); a += 4) if (a < lo || a >= hi) if (const u32 v = is(a); within(v)) entries.insert(v); entries.insert(B + q.start);
            for (u32 a = B + q.patches; a < lo; a += 4) if (const u32 v = is(a); v < w.size() && within(B + v)) entries.insert(B + v);  // what it calls first
            { const u32 v = game::be32(w.data() + 0x168); entries.insert(v & 0x80000000u ? v : B + v); }  // what the pack asks of it later
            // its jump tables: how far each place is from the table, which it finds by its table of addresses (r30, 0x8000 on)
            for (u32 a = lo + 80; a < hi; a += 4) { if (is(a) != 0x4E800420u || (is(a - 8) & 0xFC0007FFu) != 0x7C000214u || (is(a - 12) & 0xFC0007FFu) != 0x7C00002Eu) continue;
                const u32 x = is(a - 8) >> 16 & 31, y = is(a - 8) >> 11 & 31; u32 table = 0, n = 0;
                for (u32 b = a - 16; b > a - 80 && !(n && table); b -= 4) { const u32 w = is(b); if (n) {} else if (w >> 26 == 10) n = (w & 0xFFFF) + 1; else if ((w & 0xFC00FFFFu) == 0x5400D97Eu && is(b - 8) >> 26 == 34) n = 8; if (!table && w >> 26 == 32 && (w >> 16 & 31) == 30 && ((w >> 21 & 31) == x || (w >> 21 & 31) == y)) table = is(B + q.got + 0x8000 + int16_t(w)); }
                for (u32 k = 0; k < n || !n; k++) { const u32 v = n && table ? table + is(table + 4 * k) : 1; if (!within(v)) { fprintf(stderr, "%08x: a jump table that is not understood\n", a); return false; } entries.insert(v); } }
            im.code[im.codes++] = {lo, hi}; more = {lo, hi}; if (!waysBack(lo, hi)) return false;
            printf("the payload: %zu bytes, %u of them code, %d times where it is; changes: %d to code, %d to data for later\n", w.size(), hi - lo, found, sites, later);
        }
    }
    // LIFT_POKES (codes.cpp) and LIFT_CODES=<.gct>[@address-end][;another]: a mod's patches; where its lists lie is said in its gc.txt
    if (const char* p = getenv("LIFT_POKES")) if (!pokes(p)) { fprintf(stderr, "LIFT_POKES is not understood\n"); return false; }
    // LIFT_INJECTS=<folder>: lists that the mod itself reads in when a match starts. What they say to data the game does; what they
    // say to code is put in here, where it holds from the start (nothing but matches uses it)
    if (const char* folder = getenv("LIFT_INJECTS")) {
        int files = 0, changes = 0; auto isCode = [&](u32 a) { for (int k = 0; k < im.codes; k++) if (a >= im.code[k].from && a < im.code[k].to) return true; return false; };
        for (auto& e : std::filesystem::directory_iterator(folder)) if (e.path().extension() == ".gct") {
            const auto d = rd(e.path().string()); files++;
            for (size_t p = 8; p + 8 <= d.size();) {
                const u32 w = game::be32(&d[p]), v = game::be32(&d[p + 4]), at = game::MEM1 | (w & 0x01FFFFFF), kind = w >> 25; p += 8; if (w >> 28 == 0xF) break;
                u32 size = 4; const uint8_t* from = &d[p - 4]; if (kind == 3) { if (v > d.size() - p) return false; size = v; from = &d[p]; p += (v + 7) & ~7u; } else if (kind >= 0x60 && kind <= 0x63) { fprintf(stderr, "a hook in %s\n", e.path().c_str()); return false; } else if (kind != 2) continue;
                for (u32 k = 0; k + 4 <= size; k += 4) if (isCode(at + k) && memcmp(&mem[at + k - game::MEM1], from + k, 4)) { memcpy(&mem[at + k - game::MEM1], from + k, 4); changes++; }
            } }
        printf("injects: %d lists, %d changes of code put in\n", files, changes); if (!files) return false;
    }
    if (const char* name = getenv("LIFT_CODES")) {
        vector<CodeList> lists; string all = name;
        for (size_t p = 0; p < all.size();) { size_t e = all.find(';', p); if (e == string::npos) e = all.size(); string f = all.substr(p, e - p); p = e + 1;
            u32 from = 0x80550000u, to = 0x80566000u; if (const size_t q = f.find('@'); q != string::npos) { if (sscanf(f.c_str() + q, "@%x-%x", &from, &to) != 2) return false; f.resize(q); } lists.push_back({rd(f), from, to}); }
        if (!codes(lists)) return false;
        if (const char* f = getenv("LIFT_PLUGINS")) { const auto t = rd(f); if (!plugins(string(t.begin(), t.end()))) return false; }
    }
    sort(im.code, im.code + im.codes, [](const game::Range& a, const game::Range& b) { return a.from < b.from; });
    // what is asked for ahead: tools/lift/ahead.h, or for a test LIFT_AHEAD=<file with "place distance" lines>
    if (const char* name = getenv("LIFT_AHEAD")) { if (FILE* f = fopen(name, "r")) { char s[200]; unsigned p; int d; while (fgets(s, sizeof s, f)) if (sscanf(s, "%x %d", &p, &d) == 2) ahead[p].push_back(d); fclose(f); } }
    else for (auto& a : BY_DISTANCE) if (a.at) ahead[a.at].push_back(a.by);
    if (getenv("LIFT_TRACE")) {}
    else if (const char* name = getenv("LIFT_CHAINS")) { if (FILE* f = fopen(name, "r")) { char s[200]; unsigned p; int d, n = 0; while (fgets(s, sizeof s, f)) if (s[0] != '#' && sscanf(s, "%x %d", &p, &d) == 2 && n < game::CHAIN_MOST) chains[p] = {n++, d}; fclose(f); } }
    else { int n = 0; for (auto& a : game::CHAINS) if (a.at) chains[a.at] = {n++, a.by}; }
    if (!getenv("LIFT_AHEAD")) { for (auto& a : game::SOON_CODE) soon.insert({a.at, {a.what, true}}); for (auto& a : game::SOON_DATA) soon.insert({a.at, {a.what, false}}); }
    // which pieces ran in recorded play, and which in nearly every picture of it: a bit for each instruction of the game's code, from tools/often.py
    for (auto& [name, into] : {pair<const char*, set<u32>*>{"tools/lift/always.bin", &always}, {getenv("LIFT_OFTEN") ? getenv("LIFT_OFTEN") : "tools/lift/often.bin", &often}}) if (FILE* f = fopen(name, "rb")) { uint32_t a = 0x80004000u; for (int c; (c = fgetc(f)) != EOF; a += 32) for (int b = 0; b < 8; b++) if (c >> b & 1) into->insert(a + 4 * b); fclose(f); }
    return true;
}

// ---- building instructions
static u32 Df(int op, int d, int a, int i) { return u32(op) << 26 | d << 21 | a << 16 | (i & 0xFFFF); }
static u32 Xf(int op, int d, int a, int b, int x, int rc = 0) { return u32(op) << 26 | d << 21 | a << 16 | b << 11 | x << 1 | rc; }
static u32 clr(int a, int s) { return u32(30) << 26 | s << 21 | a << 16 | 0 << 11 | 0 << 6 | 1 << 5; }  // clrldi a,s,32
// A result compared with 0 as 32 bits. The forms that do it by themselves (rlwinm. extsw. extsb. srawi. ...) are among the
// instructions a PS3 takes from its slow microcode, as are lha, lmw and stmw: what they do is written out below.
static u32 test(int r) { return Df(11, 0, r, 0); }
// Is r2 among the whole-number registers of one of our instructions? Shifts and constants lie where others name a register
static bool names_r2(u32 w) {
    const u32 h = w >> 26, d = w >> 21 & 31, a = w >> 16 & 31, b = w >> 11 & 31, x = w >> 1 & 1023;
    if (h == 59 || h == 63 || h == 4 || h == 16 || h == 18 || h == 19) return false;
    if (h >= 48 && h < 56) return a == 2;
    if (h == 10 || h == 11) return a == 2;
    if (h == 46 || h == 47) return true;
    if (h == 30) return d == 2 || a == 2 || (b == 2 && (w >> 2 & 7) == 4);
    if (h == 31) {
        if (x == 339 || x == 467 || x == 371) return d == 2;
        if (x == 824 || x == 826 || x == 827) return d == 2 || a == 2;
        return d == 2 || a == 2 || b == 2;
    }
    if (h == 23) return d == 2 || a == 2 || b == 2;
    return d == 2 || a == 2;    // the rest has a constant or a shift in b's place
}
static u32 extsw(int a, int s, int rc = 0) { return Xf(31, s, a, 0, 986, rc); }
static u32 mr(int a, int s) { return Xf(31, s, a, s, 444); }
static u32 ld(int d, int off) { return Df(58, d, 13, off); }
static u32 st(int d, int off) { return Df(62, d, 13, off); }
static u32 mfs(int d, int s) { return Xf(31, d, s & 31, s >> 5, 339); }
static u32 mts(int d, int s) { return Xf(31, d, s & 31, s >> 5, 467); }
static u32 lfd(int d, int off) { return Df(50, d, 13, off); }
static u32 stfd(int d, int off) { return Df(54, d, 13, off); }
static u32 fmr(int d, int b) { return Xf(63, d, 0, b, 72); }
static u32 Af(int op, int d, int a, int b, int c, int x) { return u32(op) << 26 | d << 21 | a << 16 | b << 11 | c << 6 | x << 1; }

// clean: fine as an address, if it is one at all (li and lha may leave a small negative number); strict: the top half is clear for sure
struct State { u32 clean, strict; u32 known; u32 near; u32 val[32]; u32 gknown; u32 gval[8]; };  // near: may be a hardware address with something added
static bool same(const State& a, const State& b) { if (a.clean != b.clean || a.strict != b.strict || a.known != b.known || a.near != b.near) return false; for (int i = 0; i < 32; i++) if (a.known >> i & 1 && a.val[i] != b.val[i]) return false; if (a.gknown != b.gknown) return false; for (int i = 0; i < 8; i++) if (a.gknown >> i & 1 && a.gval[i] != b.gval[i]) return false; return true; }
static const u32 KEEP = 0xFFFFC000u | 1u << 1 | 1u << 13;

// which second halves an instruction reads
static u32 ps1_reads(u32 w) {
    D i(w); u32 A = 1u << i.a, B = 1u << i.b, C = 1u << i.c;
    if (i.op == 60 || i.op == 61) return w >> 15 & 1 ? 0 : 1u << i.d;
    if (i.op != 4) return 0;
    switch (i.x & 63) { case 7: case 39: return w >> 10 & 1 ? 0 : 1u << i.d; case 6: case 38: return 0; }
    switch (i.x & 31) {
        case 18: case 20: case 21: return A | B; case 23: case 28: case 29: case 30: case 31: return A | B | C;
        case 24: case 26: return B; case 25: return A | C; case 10: case 11: return B | C; case 12: return A; case 13: return A | C; case 14: return A | B; case 15: return A | B | C;
    }
    switch (i.x) { case 64: case 96: return A | B; case 40: case 72: case 136: case 264: return B; case 528: return 0; case 560: return B; case 592: return A; case 624: return A | B; }
    return 0;
}
static u32 ps1_writes(u32 w) {
    D i(w);
    if (i.op == 56 || i.op == 57 || i.op == 48 || i.op == 49 || i.op == 59) return 1u << i.d;
    if (i.op == 31 && (i.x == 535 || i.x == 567)) return 1u << i.d;
    if (i.op == 63 && i.x == 12) return 1u << i.d;
    if (i.op == 4 && i.x != 0 && i.x != 32 && i.x != 64 && i.x != 96 && i.x != 1014 && (i.x & 63) != 7 && (i.x & 63) != 39) return 1u << i.d;
    return 0;
}

// which floats an instruction reads and writes
static u32 f_reads(u32 w) {
    D i(w); u32 A = 1u << i.a, B = 1u << i.b, C = 1u << i.c, X = 1u << i.d; int x5 = i.x & 31, x6 = i.x & 63;
    if (i.op >= 52 && i.op <= 55) return X; if (i.op == 60 || i.op == 61) return X;
    if (i.op == 31) return i.x == 663 || i.x == 695 || i.x == 727 || i.x == 759 || i.x == 983 ? X : 0;
    if (i.op == 4) { if (i.x == 1014 || x6 == 6 || x6 == 38) return 0; if (x6 == 7 || x6 == 39) return X; 
        switch (x5) { case 18: case 20: case 21: return A | B; case 23: case 28: case 29: case 30: case 31: case 14: return A | B | C; case 24: case 26: return B; case 25: case 11: case 12: return A | C; case 10: case 13: return A; case 15: return A | B; }
        switch (i.x) { case 0: case 32: case 528: return A | B; case 40: case 72: case 136: case 264: case 592: return B; case 560: return A; case 64: case 96: case 624: return 0; } return A | B | C; }
    if (i.op == 59 || i.op == 63) return i.op == 63 && (i.x == 583 || i.x == 70 || i.x == 38 || i.x == 134 || i.x == 64) ? 0 : i.op == 63 && (x5 == 12 || x5 == 14 || x5 == 15 || x5 == 8 || x5 == 7) ? B : x5 == 0 || x5 == 18 || x5 == 20 || x5 == 21 ? A | B : x5 == 22 || x5 == 24 || x5 == 26 ? B : x5 == 25 ? A | C : A | B | C;
    return 0;
}
u32 f_writes(u32 w) {
    D i(w); u32 X = 1u << i.d; int x6 = i.x & 63;
    if (i.op >= 48 && i.op <= 51) return X; if (i.op == 56 || i.op == 57 || i.op == 59) return X;
    if (i.op == 31) return i.x == 535 || i.x == 567 || i.x == 599 || i.x == 631 ? X : 0;
    if (i.op == 4) return i.x == 1014 || x6 == 7 || x6 == 39 || i.x == 0 || i.x == 32 || i.x == 64 || i.x == 96 ? 0 : X;
    if (i.op == 63) return i.x == 0 || i.x == 32 || i.x == 64 || i.x == 711 || i.x == 70 || i.x == 38 || i.x == 134 ? 0 : X;
    return 0;
}

// which whole-number registers an instruction reads, and which it sets. What is not known here reads all of them
u32 g_moves(u32 w, bool sets) {
    D i(w); const u32 A = 1u << i.a, B = 1u << i.b, X = 1u << i.d, A0 = i.a ? A : 0; const bool up = i.op & 1;
    if (w == 0x60000000u) return 0; if (i.op == 31 && i.x == 316 && i.d == i.b) return sets ? A : 0;  // (xor with itself is 0)
    if (i.op == 3 || i.op == 10 || i.op == 11) return sets ? 0 : A;
    if (i.op == 7 || i.op == 8 || i.op == 12 || i.op == 13) return sets ? X : A; if (i.op == 14 || i.op == 15) return sets ? X : A0;
    if (i.op == 20) return sets ? A : X | A; if (i.op == 21 || (i.op >= 24 && i.op <= 29)) return sets ? A : X; if (i.op == 23) return sets ? A : X | B;
    if ((i.op >= 32 && i.op <= 35) || (i.op >= 40 && i.op <= 43)) return sets ? X | (up ? A : 0) : A0; if ((i.op >= 36 && i.op <= 39) || i.op == 44 || i.op == 45) return sets ? (up ? A : 0) : A0 | X;
    if (i.op == 46) return sets ? ~0u << i.d : A0; if (i.op == 47) return sets ? 0 : A0 | ~0u << i.d;
    if (i.op >= 48 && i.op < 56) return sets ? (up ? A : 0) : A0; if (i.op == 56 || i.op == 57 || i.op == 60 || i.op == 61) return sets ? (up ? A : 0) : A0;
    if (i.op == 59 || i.op == 63 || i.op == 16 || i.op == 18 || i.op == 19) return 0;
    if (i.op == 4) { const unsigned y = i.x & 63; return y == 6 || y == 7 || i.x == 1014 ? (sets ? 0 : A0 | B) : y == 38 || y == 39 ? (sets ? A : A | B) : 0; }
    if (i.op == 31) switch (i.x) {
        case 23: case 87: case 279: case 343: case 534: case 790: case 20: return sets ? X : A0 | B; case 55: case 119: case 311: case 375: return sets ? X | A : A | B;
        case 151: case 215: case 407: case 662: case 918: case 150: return sets ? 0 : A0 | B | X; case 183: case 247: case 439: return sets ? A : A | B | X;
        case 535: case 599: case 663: case 727: case 983: return sets ? 0 : A0 | B; case 567: case 631: case 695: case 759: return sets ? A : A | B;
        case 28: case 60: case 444: case 316: case 412: case 476: case 284: case 124: case 24: case 536: case 792: return sets ? A : X | B; case 824: case 26: case 954: case 922: return sets ? A : X;
        case 0: case 32: case 4: return sets ? 0 : A | B; case 19: case 339: case 371: case 83: return sets ? X : 0; case 144: case 467: case 146: return sets ? 0 : X;
        case 54: case 86: case 278: case 246: case 470: case 982: case 1014: return sets ? 0 : A0 | B; case 598: case 854: return 0;
        case 597: case 725: { u32 m = 0; const int n = ((w >> 11 & 31 ? w >> 11 & 31 : 32) + 3) / 4; for (int q = 0; q < n; q++) m |= 1u << ((w >> 21) + q & 31); return (w >> 1 & 0x3FF) == 597 ? sets ? m : A0 : sets ? 0 : A0 | m; }
        case 266: case 40: case 235: case 75: case 11: case 491: case 459: case 10: case 138: case 8: case 136: return sets ? X : A | B; case 104: case 202: case 234: case 200: case 232: return sets ? X : A;
    }
    return sets ? 0 : ~0u;
}

void Lift::run() {
    using game::be32;
    index.assign(mem.size() / 4, -1);
    auto word = [&](u32 a) { return be32(&mem[a - game::MEM1]); };
    for (int c = 0; c < im.codes; c++) for (u32 a = im.code[c].from; a < im.code[c].to; a += 4) { index[(a - game::MEM1) >> 2] = int(ins.size()); ins.push_back({a, word(a), 0, 0, false, false, 0}); }
    const int N = int(ins.size()); save.assign(N, 0);
    // ---- where code can be entered
    for (u32 a = game::MEM1 + 0x4000; a + 4 <= game::HOMES; a += 4) if (at(a) < 0) { u32 v = word(a); if (!(v & 3) && at(v) >= 0) entries.insert(v); }
    vector<int> target(N, -1);
    for (int k = 0; k < N; k++) {
        D i(ins[k].w); u32 a = ins[k].at, w = ins[k].w;
        if (!k || ins[k - 1].at + 4 != a) ins[k].leader = true;
        if (i.op == 18 || i.op == 16) {
            u32 t = i.op == 18 ? game::branch(a, w) : (w & 2 ? 0 : a) + (i.imm & ~3); int g = at(t);
            if (g < 0) { odd["branch out of the code"].push_back(a); target[k] = -1; } else { target[k] = g; ins[g].leader = true; if (w & 1) entries.insert(t); }
        }
        bool end = (i.op == 18 && !(w & 1)) || (i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50) && !(w & 1) && (i.d & 20) == 20);
        if (k + 1 < N && (i.op == 18 || i.op == 16 || (i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50)))) { ins[k + 1].leader = true; (void)end; }
        // stfd fX,o(r1) / psq_st fX,o+8(r1) at a function's start, and the reverse at its end: keeping the register whole
        // (other instructions may lie between the two)
        if (i.a == 1 && (i.op == 60 || i.op == 56)) for (int j = 1; j <= 5; j++) {
            int q = i.op == 60 ? k - j : k + j; if (q < 0 || q >= N) break; D p(ins[q].w); int o = int(w << 20) >> 20;
            if (p.op == (i.op == 60 ? 54u : 50u) && p.a == 1 && p.d == i.d && (p.imm + 8 == o || p.imm + 16 == o)) { save[k] = 1; break; }
        }
        // the same in a function with a large stack: li rB,o+8 / psq_stx fX,r1,rB
        if (i.op == 4 && i.a == 1 && ((i.x & 63) == 6 || (i.x & 63) == 7) && !(w >> 7 & 15)) {
            const bool stores = (i.x & 63) == 7; int o = 0; bool set = false;
            for (int j = 1; j <= 5 && k >= j && !set; j++) { D p(ins[k - j].w); if (p.op == 14 && !p.a && p.d == i.b) { o = p.imm; set = true; } else if (p.op == 18 || p.op == 16 || p.op == 19) break; }
            if (set) for (int j = 1; j <= 5; j++) { int q = stores ? k - j : k + j; if (q < 0 || q >= N) break; D p(ins[q].w); if (p.op == (stores ? 54u : 50u) && p.a == 1 && p.d == i.d && p.imm + 8 == o) { save[k] = 1; break; } }
        }
        if (i.a == 1 && i.d >= 14 && (i.op == 60 || i.op == 56) && !save[k]) odd["pair save without its other half"].push_back(a);
    }
    // code nothing is seen to reach is taken to be reached from elsewhere
    vector<u32> unseen; auto listed = [&](u32 a) { for (auto& r : lists) if (a >= r.from && a < r.to) return true; return false; };
    { vector<char> reached(N, 0); for (int k = 0; k < N; k++) if (target[k] >= 0) reached[target[k]] = 1;
      vector<char> filler(N, 0);  // empty instructions between a jump and a loop: nothing runs them
      for (int k = 0; k < N; k++) { bool falls = false; if (k && ins[k - 1].at + 4 == ins[k].at) { u32 w = ins[k - 1].w; D i(w); falls = !((i.op == 18 && !(w & 1)) || (i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50) && !(w & 1) && (i.d & 20) == 20)); } if (k && filler[k - 1]) falls = false; if (!falls && !reached[k]) { if (ins[k].w == 0x60000000u && !entries.count(ins[k].at)) filler[k] = 1; else if (!(k && filler[k - 1])) { if (k && ins[k - 1].at + 4 == ins[k].at && listed(ins[k].at)) unseen.push_back(ins[k].at); else entries.insert(ins[k].at); } } } }
    // (in a mod's lists it may as well be a table, which has to stay as it is: the console is not told of it)
    // addresses of code put together in registers: lis + addi
    for (int k = 1; k < N; k++) { D i(ins[k].w); if (i.op != 14 || !i.a) continue; for (int j = k - 1; j >= 0 && j > k - 24; j--) { D p(ins[j].w); if (p.op == 15 && p.d == i.a) { if (!p.a) { u32 v = (u32(p.imm) << 16) + i.imm; if (!(v & 3) && at(v) >= 0) entries.insert(v); } break; } } }
    // the same with the lis far above the addi, before a loop: any lis of that register in the function counts, if a function
    // begins at the address it makes
    { auto ends = [&](int k) { const u32 w = ins[k].w; D i(w); return w == 0 || w == 0x60000000u || (i.op == 18 && !(w & 1)) || (i.op == 19 && (i.x == 16 || i.x == 528) && !(w & 1) && (i.d & 20) == 20); };
      for (int k = 1; k < N; k++) { D i(ins[k].w); if (i.op != 14 || !i.a || i.a == 1) continue;
        for (int j = k - 1; j >= 0 && ins[j].w; j--) { D p(ins[j].w); if (p.op == 37 && p.d == 1 && p.a == 1) break;
            if (p.op != 15 || p.a || p.d != i.a) continue; const u32 v = (u32(p.imm) << 16) + i.imm; const int t = v & 3 ? -1 : at(v);
            if (t > 0 && (ins[t - 1].at + 4 != ins[t].at || ends(t - 1)) && entries.insert(v).second) { count["function found by a lis far away"]++; if (getenv("FAR")) fprintf(stderr, "far %08x from %08x\n", v, ins[k].at); } } } }
    for (u32 a : unseen) if (entries.insert(a).second) silent.insert(a);
    silent.insert(numbers.begin(), numbers.end());
    // data among the code, and the empty words between functions
    for (auto e = entries.begin(); e != entries.end();) if ((*e >= game::START_TABLE.from && *e < game::START_TABLE.to) || (at(*e) >= 0 && (!word(*e) || (*e >= more.from && *e < more.to && word(*e) >> 26 == 0))))  // (a payload has how far its table is before many a function)
         e = entries.erase(e); else ++e;
    for (auto& h : hle) entries.insert(h.first);
    for (uint32_t a : game::INSIDE) entries.insert(a);
    for (uint32_t a : game::WAITS) entries.insert(a);
    if (asks.to) { for (uint32_t a : game::STOPS) entries.insert(a); entries.insert(game::NEXT_PICTURE); }
    for (u32 a : entries) if (at(a) >= 0) ins[at(a)].leader = true;
    vector<char> entry(N); for (u32 a : entries) if (at(a) >= 0) entry[at(a)] = 1;

    // ---- second halves of floats that a single result has to fill as well
    vector<u32> live(N, 0);
    {
        bool more = true; vector<u32> in(N, 0);
        while (more) {
            more = false;
            for (int k = N - 1; k >= 0; k--) {
                D i(ins[k].w); u32 o = 0; bool call = (i.op == 18 || i.op == 16 || i.op == 19) && ins[k].w & 1;
                bool falls = !((i.op == 18 && !(ins[k].w & 1)) || (i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50) && !(ins[k].w & 1) && (i.d & 20) == 20));
                if (falls && k + 1 < N && ins[k + 1].at == ins[k].at + 4) o |= in[k + 1];
                if (call) o &= 0xFFFFC000u; else if (target[k] >= 0) o |= in[target[k]];
                live[k] = o;
                u32 v = (o & ~ps1_writes(ins[k].w)) | (save[k] ? 0 : ps1_reads(ins[k].w));
                if (v != in[k]) { in[k] = v; more = true; }
            }
        }
    }

    // ---- the floats (lower half) and second halves (upper half) that are still needed
    typedef uint64_t u64; const u64 ALL = ~0ull, KEPT = 0xFFFFC000FFFFC000ull, ARGS = 0x3FFEull;
    // a function that changes a second half its caller counts on puts it back itself, straight to memory (save): at its end
    // none of these is waiting in a float
    const u64 LEFT = 0xFFFFC000ull;
    // functions give floats back in f1 and f2 only. 63 places of this game look as if they read others after a call: 62 by way
    // of GXGetTexBufferSize, whose jump table is taken too wide (into GXInitSpecularDirHA), and 8012AE24, where the game itself
    // leaves the number unset for a state that does not exist.
    const u64 RETURNED = 0x600000006ull;
    vector<u64> fin(N, 0), fout(N, 0);
    // small functions without a jump that set no float (they save registers, say): what the caller has in floats is still
    // there afterwards, and has to stay there. And functions like printf save the floats they may have been given.
    vector<char> quiet(N, 0), maybe(N, 0);
    for (int k = 0; k < N; k++) {
        if (ins[k].w >> 16 == 0x4086u) for (int q = 1; q <= 16 && k + q < N; q++) { D i(ins[k + q].w); if (i.op == 54 && i.a == 1 && i.d >= 1 && i.d <= 8) maybe[k + q] = 1; }
        if (target[k] < 0 || !(ins[k].w & 1)) continue;
        for (int q = target[k], n = 0; n < 64 && q < N; q++, n++) { const u32 w = ins[q].w; D i(w); if (w == 0x4E800020u) { quiet[target[k]] = 1; quiet[q] = 2; break; } if (i.op == 18 || i.op == 16 || i.op == 17 || i.op == 19 || (f_writes(w) && !save[q]) || hle.count(ins[q].at)) break; }
    }
    // where a jump through a table can go: the places in the same function that are reached from elsewhere (or another
    // function altogether, with its arguments)
    std::map<int, vector<int>> table;
    auto begins = [&](int k) { D i(ins[k].w); return i.op == 37 && i.d == 1 && i.a == 1; };
    for (int k = 0; k < N; k++) { D i(ins[k].w); if (i.op != 19 || i.x != 528 || ins[k].w & 1) continue;
        auto& t = table[k];
        // a jump table is read with an index (lwzx); a plain address is another function, which gets its arguments and no more
        int reg = -1; bool indexed = false; for (int q = k - 1; q > 0 && q > k - 16; q--) { D p(ins[q].w);
            if (reg < 0) { if (p.op == 31 && p.x == 467 && (ins[q].w >> 16 & 31) == 9) reg = p.d; continue; }
            if (p.op == 31 && p.x == 23 && int(p.d) == reg) { indexed = true; break; } if (p.op == 32 && int(p.d) == reg) break; }
        if (!indexed) { count["jump to another function"]++; continue; }
        count["jump table"]++;
        for (int q = k + 1; q < N && !begins(q); q++) if (entry[q]) t.push_back(q);
        for (int q = k; q >= 0; q--) { if (entry[q]) t.push_back(q); if (begins(q)) break; } }
    // code from which no instruction with a float can be reached, up to the return
    vector<char> floats_near(N, 0);
    for (bool more = true; more;) {
        more = false;
        for (int k = N - 1; k >= 0; k--) if (!floats_near[k]) {
            const u32 w = ins[k].w; D i(w); const bool link = w & 1, reg = i.op == 19 && (i.x == 16 || i.x == 528), jump = i.op == 18 || i.op == 16 || reg, always = i.op == 18 || ((i.op == 16 || reg) && (i.d & 20) == 20);
            bool f = f_reads(w) || f_writes(w) || i.op == 17 || (i.op == 19 && i.x == 50) || (reg && (link || i.x == 528)) || (jump && !reg && (target[k] < 0 || floats_near[target[k]]));
            if (!(jump && always && !link)) f |= k + 1 >= N || ins[k + 1].at != ins[k].at + 4 || floats_near[k + 1];
            if (f) floats_near[k] = 1, more = true;
        }
    }
    // which number formats a function may set, itself or through what it calls. What the game sets before a call it uses
    // after it without setting it again: only a function that sets formats for its caller changes them. A call through a
    // register says nothing, but the game counts on its own formats there all the same.
    vector<uint8_t> sets(N, 0);
    for (bool more = true; more;) { more = false; for (int k = N - 1; k >= 0; k--) { if (hle.count(ins[k].at)) continue;  /* ours leave the formats alone */ const u32 w = ins[k].w; D i(w); uint8_t v = sets[k];
        if (i.op == 31 && i.x == 467) { const int n = (w >> 16 & 31) | (w >> 6 & 0x3E0); if (n >= 912 && n < 920) v |= 1 << (n - 912); }
        const bool link = w & 1, reg = i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50), always = i.op == 18 || ((i.op == 16 || reg) && (i.d & 20) == 20);
        if ((i.op == 18 || i.op == 16) && target[k] >= 0) v |= sets[target[k]];
        if (!((i.op == 18 || i.op == 16 || reg) && always && !link) && k + 1 < N && ins[k + 1].at == ins[k].at + 4) v |= sets[k + 1];
        if (v != sets[k]) sets[k] = v, more = true; } }
    auto needed = [&](bool sure, u64 back) {  // sure: whatever is not known counts as needed. back: what is read after a call
        fill(fin.begin(), fin.end(), 0); const u64 dark = sure ? ALL : 0;
        for (bool more = true; more;) {
            more = false;
            for (int k = N - 1; k >= 0; k--) {
                const u32 w = ins[k].w; D i(w); const bool link = w & 1, reg = i.op == 19 && (i.x == 16 || i.x == 528), jump = i.op == 18 || i.op == 16 || reg, always = i.op == 18 || ((i.op == 16 || reg) && (i.d & 20) == 20);
                const u64 next = k + 1 < N && ins[k + 1].at == ins[k].at + 4 ? fin[k + 1] : dark; u64 o;
                if (jump && link) { o = (reg ? (sure ? ARGS : 0) : target[k] >= 0 ? fin[target[k]] & (quiet[target[k]] == 1 ? ALL : ~KEPT) : dark) | (next & (KEPT | back));  // that a function saves what it has to keep does not mean that we need it
                    if (!always || (target[k] >= 0 && (quiet[target[k]] == 1 || !floats_near[target[k]]))) o |= next; else if (!sure && (next & RETURNED & ~KEPT & ~back)) { back |= next & RETURNED & ~KEPT; more = true; } }
                else if (jump) {
                    if (!reg) o = target[k] >= 0 ? fin[target[k]] : dark;
                    else if (i.x == 16) o = (sure ? quiet[k] == 2 ? ALL : LEFT : 0) | back;
                    else { o = sure ? ARGS | LEFT : 0; for (int t : table[k]) o |= fin[t]; }
                    if (!always) o |= next; }
                else o = i.op == 19 && i.x == 50 ? dark : next;
                fout[k] = o;
                const bool out = i.op >= 60 || (i.op == 4 && (i.x & 63) == 7);  // of a save: to the stack
                u64 r = save[k] ? (out ? u64(1u << i.d) << 32 : 0) : (!sure && maybe[k] ? 0 : f_reads(w)) | u64(ps1_reads(w) & ~(!sure && i.op == 4 && (i.x & 31) == 10 && i.c == i.d ? 1u << i.d : 0)) << 32, x = save[k] ? (!out ? u64(1u << i.d) << 32 : 0) : f_writes(w) | u64(ps1_writes(w)) << 32;
                u64 v = (o & ~x) | r; /* what ours reads is what the function it stands in for reads */
                if (v != fin[k]) { fin[k] = v; more = true; }
            }
        }
        return back;
    };
    const u64 back = needed(false, 2); needed(true, back); after_call = u32(back); after_call2 = u32(back >> 32);
    // the floats a function borrows from its caller: free from its first instruction to its last
    vector<int> lent(N, 0); { int n = 0; for (auto& l : game::LENDS) { const int a = at(l.from), b = at(l.to - 4); if (a < 0 || b < 0 || l.n > 8 || ins[b].w != 0x4E800020u) { odd["no function to lend floats to"].push_back(l.from); n++; continue; }
        const u32 regs = ((1u << l.n) - 1) << 14; bool good = true;
        for (int k = a; k <= b; k++) { const u32 w = ins[k].w; D i(w); if ((f_reads(w) | f_writes(w) | ps1_reads(w) | ps1_writes(w)) & regs || (i.op == 19 && i.x == 16 && k != b && !(w & 1)) || (i.op == 19 && i.x == 528 && !(w & 1)) || ((i.op == 16 || i.op == 18) && !(w & 1) && (target[k] <= a || target[k] > b))) good = false; }
        for (int k = 0; k < N; k++) if (target[k] > a && target[k] <= b && (k < a || k > b)) good = false;
        if (!good) { odd["floats not lent"].push_back(l.from); n++; continue; }
        for (int k = a; k <= b; k++) { fin[k] &= ~(u64(regs) << 32 | regs); fout[k] &= ~(u64(regs) << 32 | regs); } lent[a] = n * 16 + l.n; lent[b] = -(n * 16 + l.n); count["function with floats of its caller's"]++; n++; } }
    flive.resize(N); for (int k = 0; k < N; k++) flive[k] = u32(fout[k]);

    // ---- the whole-number registers that are still needed, the same way: a function may leave numbers in the ones it need not
    // keep only where some code reads them after a call
    glive.assign(N, ~0u); {
        const u32 LOST = 0x1FE1u;  // r0, r5 to r12: a function's caller cannot count on them
        vector<u32> in(N);
        // functions that some caller does count on (those that save registers for others leave alone what they do not name)
        stays.assign(N, 0); std::map<int, u32> asked;
        // A pack puts calls into the middle of the game's functions, and pieces that the game jumps to and that call in turn: there
        // the game counts on what a Wii happens to leave in the others. All that such a call comes through leaves those alone (below)
        vector<u32> kept(N, 0); vector<char> laid(N, 0); if (looks.to) {
            for (int k = 0; k < N; k++) if (laidCalls.count(ins[k].at)) laid[k] = 1;
            auto pack = [&](int k) { return k >= 0 && inPack(ins[k].at); }; // only pieces that go back into the middle of a function: a whole function in place of another keeps to the rules
            for (int k = 0; k < N; k++) { D i(ins[k].w); if (pack(k) || (i.op != 18 && i.op != 16) || ins[k].w & 1 || !pack(target[k])) continue;
                vector<int> open{target[k]}, calls; std::set<int> seen; bool back = false;
                while (!open.empty()) { const int q = open.back(); open.pop_back(); if (q >= 0 && !pack(q)) { const u32 w = q ? ins[q - 1].w : 0; back |= !(w == 0x4E800020u || !w || w == 0x4E800420u || begins(q)); continue; } if (q < 0 || !seen.insert(q).second) continue;
                    D e(ins[q].w); const bool r = e.op == 19 && (e.x == 16 || e.x == 528), goes = e.op == 18 || e.op == 16 || r, l = ins[q].w & 1, all = e.op == 18 || ((e.op == 16 || r) && (e.d & 20) == 20);
                    if (goes && l) calls.push_back(q); if (goes && !l) { if (!r) open.push_back(target[q]); if (all) continue; } if (q + 1 < N && ins[q + 1].at == ins[q].at + 4) open.push_back(q + 1); }
                if (back) for (int q : calls) laid[q] = 1; } }
        // printf and the like put r5 to r10 away side by side, whether they were given anything in them or not
        given.assign(N, 0);
        for (int k = 0; k < N; k++) { D a(ins[k].w); if (a.op != 36 || a.a != 1 || a.d != 10) continue; u32 all = 0;  // r10's place says where the others' are
            auto each = [&](auto what) { for (int q = std::max(0, k - 40); q < N && q < k + 8; q++) { D b(ins[q].w); if (b.op == 36 && b.a == 1 && b.d >= 3 && b.d <= 10 && b.imm == a.imm - 4 * (10 - int(b.d))) what(q, b.d); } };
            each([&](int, int r) { all |= 1u << r; }); if ((all & 0x7C0u) == 0x7C0u) each([&](int q, int) { given[q] = 1; }); }
        auto flow = [&](bool sure, u32 back) {
            fill(in.begin(), in.end(), 0u); const u32 dark = sure ? ~0u : 0;
            for (bool more = true; more;) { more = false; for (int k = N - 1; k >= 0; k--) {
                const u32 w = ins[k].w; D i(w); const bool link = w & 1, reg = i.op == 19 && (i.x == 16 || i.x == 528), jump = i.op == 18 || i.op == 16 || reg, always = i.op == 18 || ((i.op == 16 || reg) && (i.d & 20) == 20);
                const u32 next = k + 1 < N && ins[k + 1].at == ins[k].at + 4 ? in[k + 1] : dark; u32 o;
                if (jump && link) {
                    if (!sure && target[k] >= 0 && laid[k] && next & LOST & ~kept[k]) { kept[k] |= next & LOST; more = true; }
                    if (const u32 odd = !sure ? next & LOST & ~back & ~kept[k] : 0) {
                        // a function that goes straight to its end may leave them alone (the ones that save registers for others
                        // are called that way). Any other follows the rules, and so does one that is called through a pointer.
                        const int to = target[k];
                        if (to >= 0 && odd & ~asked[to]) { asked[to] |= odd; int q = to; for (; q < N && q < to + 64; q++) { D e(ins[q].w); if (e.op >= 16 && e.op <= 19) break; }
                            if (q < N && ins[q].w == 0x4E800020u) { stays[q] |= odd; more = true; } else if (getenv("LIFT_LIVE")) fprintf(stderr, "%08x reads %08x after a call of %08x\n", ins[k].at, odd, ins[to].at); } }
                    // what is needed behind the call and may not survive it: the way through the function itself says so (stays)
                    o = reg || target[k] < 0 ? (next & (~LOST | back)) | dark : (next & (~LOST | kept[k])) | in[target[k]]; }
                else if (jump) { if (!reg) o = target[k] >= 0 ? in[target[k]] : dark; else if (i.x == 16) o = (sure ? ~LOST : 0) | back | stays[k]; else { o = dark; for (int q : table[k]) o |= in[q]; } if (!always) o |= next; }
                else o = i.op == 19 && i.x == 50 ? dark : next;
                glive[k] = o; const u32 v = (o & ~g_moves(w, true)) | (sure || (g_moves(w, false) != ~0u && !given[k]) ? g_moves(w, false) : 0); if (v != in[k]) { in[k] = v; more = true; }
            } }
            return back;
        };
        const u32 back = flow(false, 0);
        if (const char* e = getenv("LIFT_WHY")) {  // from there on, the way to where register LIFT_REG is read
            const u32 bit = 1u << atoi(getenv("LIFT_REG")); vector<int> open{at(strtoul(e, 0, 16))}; std::map<int, int> from; from[open[0]] = -1;
            for (size_t n = 0; n < open.size(); n++) { const int k = open[n]; const u32 w = ins[k].w; D i(w);
                if (g_moves(w, false) != ~0u && !given[k] && g_moves(w, false) & bit) { vector<int> way; for (int q = k; q >= 0; q = from[q]) way.push_back(q); int last = -1;
                    for (size_t q = way.size(); q-- > 0;) { if (last < 0 || ins[way[q]].at != ins[last].at + 4 || !q) fprintf(stderr, "why: %08x %08x\n", ins[way[q]].at, ins[way[q]].w); last = way[q]; } break; }
                auto go = [&](int q) { if (q >= 0 && q < N && in[q] & bit && !from.count(q)) { from[q] = k; open.push_back(q); } };
                const bool r = i.op == 19 && (i.x == 16 || i.x == 528), j = i.op == 18 || i.op == 16 || r, all = i.op == 18 || ((i.op == 16 || r) && (i.d & 20) == 20);
                if (j && !r) go(target[k]); if (r && i.x == 528) for (int q : table[k]) go(q); if (!(j && all && !(w & 1)) && glive[k] & bit) go(k + 1); } }
        flow(true, back);
        for (int k = 0; k < N; k++) if (kept[k]) { count["call that a pack counts on to keep a register"]++; vector<int> open{target[k]}; std::set<int> seen;
            while (!open.empty()) { const int q = open.back(); open.pop_back(); if (q < 0 || q >= N || !seen.insert(q).second) continue; glive[q] |= kept[k];
                D e(ins[q].w); const bool r = e.op == 19 && (e.x == 16 || e.x == 528), goes = e.op == 18 || e.op == 16 || r, l = ins[q].w & 1, all = e.op == 18 || ((e.op == 16 || r) && (e.d & 20) == 20);
                if (goes) { if (!r) open.push_back(target[q]); else if (e.x == 528) for (int t : table[q]) open.push_back(t); if (all && !l) continue; }
                if (q + 1 < N && ins[q + 1].at == ins[q].at + 4) open.push_back(q + 1); }
            if (getenv("LIFT_LIVE")) fprintf(stderr, "%08x keeps %08x through a call of %08x, %zu instructions\n", ins[k].at, kept[k], ins[target[k]].at, seen.size()); }
        if (getenv("LIFT_LIVE")) fprintf(stderr, "registers read after a call that need not survive it: %08x\n", back);
    }

    // ---- second halves held in floats that nobody needs at the time, instead of in memory: a PS3 waits long for
    // something that was only just written. Only within a run of instructions without a jump.
    // LIFT_TRACE="<profiles>": the parts of the code that ran in those (tools/profile.py) write down where they are and which
    // memory they touch, two million places at 0x93800000 (debug/touch.txt has them begin anew: ps3/src/gx_front.cpp) (tools/cache.cpp reads them)
    std::vector<char> ran;
    if (const char* list = getenv("LIFT_TRACE")) { ran.assign(0x70000, 0); std::istringstream names(list); std::string one; while (names >> one) if (FILE* f = fopen(one.c_str(), "rb")) { uint8_t b[4]; if (fread(b, 1, 4, f) == 4) for (size_t n = 0; n < ran.size() && fread(b, 1, 4, f) == 4; n++) if (b[0] | b[1] | b[2] | b[3]) ran[n] = 1; fclose(f); } }
    const bool tracing = !ran.empty(), counting = tracing || getenv("LIFT_COUNT") != nullptr;
    const bool lean = counting && !strcmp(getenv("LIFT_COUNT") ? getenv("LIFT_COUNT") : "", "blocks");  // only how often each block runs: a pack's program with all of it is too large for its jumps
    int half[32]; u32 dirty = 0, busy = 0; fill(half, half + 32, -1);
    bool r2fifo = false, fifo_now = false; int fifo_at = 0;  // r2 holds the place in the graphics fifo, this much behind

    // A register whose value got lost on the way (a jump through a table, say): the nearest instruction above that sets it
    // tells when it is the upper half of a hardware address. 0: it is not.
    std::map<std::pair<int, int>, u32> above;
    auto upper = [&](int k, int r) -> u32 {
        auto f = above.insert({{k, r}, 0}); if (!f.second) return f.first->second;
        for (int j = k - 1; j >= 0 && k - j < 6000; j--) {
            D i(ins[j].w); const int a = i.a, d = i.d;
            if (i.op == 15 && d == r) { u32 v = u32(i.imm) << 16; return f.first->second = !a && v >> 25 == 0xCC000000u >> 25 ? v : 0; }
            if (ins[j].w == 0x4E800020u && r < 14) return 0;
            if (i.op == 37 && d == 1 && a == 1) return 0;                                       // the function starts here
            if ((i.op == 32 && a == 1 && d == r && r >= 14) || (i.op == 46 && r >= 14)) continue;  // a way out of the function
            if ((i.op == 18 || i.op == 16 || i.op == 19) && ins[j].w & 1 && r < 14) return 0;
            bool sets = false;
            if (i.op == 7 || i.op == 8 || (i.op >= 12 && i.op <= 14)) sets = d == r;
            else if (i.op >= 20 && i.op <= 29) sets = a == r;
            else if (i.op >= 32 && i.op < 56) sets = (i.op < 44 && i.op != 36 && i.op != 37 && i.op != 38 && i.op != 39 && d == r) || (i.op & 1 && i.op != 47 && a == r);
            else if (i.op == 57 || i.op == 61) sets = a == r;
            else if (i.op == 31) sets = a == r || d == r;   // more than needed: then nothing is said
            if (sets) return 0;
        }
        return 0;
    };

    // ---- the second factors of single products that have more bits than a single (what a double sum or an estimate gives). The
    // Wii rounds them to 25 bits, a PS3 does not.
    std::set<int> factors;
    {   auto makes = [&](u32 w) { D i(w); const int y = i.x & 31; return (i.op == 63 && (y == 18 || (y >= 20 && y <= 22) || y == 25 || y == 26 || y >= 28) && !(y < 18)) || ((i.op == 50 || i.op == 51) && i.a != 1); };
        for (int k = 0; k < N; k++) if (makes(ins[k].w)) {
            std::set<std::pair<int, int>> been; vector<std::pair<int, int>> todo{{k + 1, int(D(ins[k].w).d)}};
            while (!todo.empty()) { auto [j, r] = todo.back(); todo.pop_back();
                while (j >= 0 && j < N && been.insert({j, r}).second) { const u32 w = ins[j].w; D i(w); const int y = i.x & 31;
                    if (int(i.c) == r && ((i.op == 59 && (y == 25 || y >= 28)) || (i.op == 4 && ((y >= 12 && y <= 15) || y == 25 || y >= 28) && i.x != 1014))) factors.insert(j);
                    if (i.op == 63 && (i.x == 72 || i.x == 40 || i.x == 264) && int(i.b) == r && int(i.d) != r) todo.push_back({j + 1, int(i.d)});
                    if (f_writes(w) >> r & 1) break;
                    if (i.op == 18 && !(w & 1)) { j = at(game::branch(ins[j].at, w)); continue; } if (i.op == 18 && r < 14) break;
                    if (i.op == 16) { todo.push_back({at(ins[j].at + i.imm / 4 * 4), r}); } if (i.op == 19 && (i.x == 16 || i.x == 528) && (i.d & 20) == 20 && !(w & 1)) break; if (i.op == 19 && w & 1 && r < 14) break;
                    if (j + 1 >= N || ins[j + 1].at != ins[j].at + 4) break; j++; } } } }
    // the registers the estimates may use up: four that nobody needs there
    vector<u32> lose(N, 0); for (int k = 0; k < N; k++) { D i(ins[k].w); const int y = i.x & 31; if (!((i.op == 59 && y == 24) || (i.op == 63 && y == 26) || (i.op == 4 && (y == 24 || y == 26)))) continue; u32 m = ~(glive[k] | g_moves(ins[k].w, false) | g_moves(ins[k].w, true)) & 0x1FF8u; while (__builtin_popcount(m) > 4) m &= m - 1; lose[k] = m; }
    // and one for each load that remembers: its own result's, or one that nobody needs there
    auto takes = [&](int k) { D i(ins[k].w); return (i.op >= 32 && i.op <= 35) || i.op == 40 || i.op == 41 || i.op == 42 || i.op == 43 || (i.op == 31 && (i.x == 23 || i.x == 87 || i.x == 279 || i.x == 343)) ? int(i.d) : -1; };
    for (auto& [a, c] : chains) { const int k = at(a); if (k < 0) { count["nothing there to remember"]++; continue; } D i(ins[k].w); const int d = takes(k); if (d >= 0 && d != int(i.a) && !(i.op == 31 && d == int(i.b))) lose[k] = 1u << d;
        else { u32 m = ~(glive[k] | g_moves(ins[k].w, false) | g_moves(ins[k].w, true)) & 0x1FF9u; lose[k] = m ? m & -m : 0; } }
    // of those, the ones whose factor is a root's estimate a few instructions above: it comes rounded from there (twice: the estimate)
    std::map<int, int> rounds; std::set<int> twice;
    for (int k : factors) { D i(ins[k].w); if (i.op != 59) continue; for (int q = k; q > 0 && q > k - 8 && !ins[q].leader; ) { q--; D e(ins[q].w); if (ins[q].at + 4 != ins[q + 1].at) break; if (e.op == 63 && (e.x & 31) == 26) { if (e.d == i.c) rounds[k] = q, twice.insert(q); break; } if (e.op >= 16 && e.op <= 19) break; if (f_writes(ins[q].w) >> i.c & 1) break; if ((e.op == 59 && (e.x & 31) == 24) || (e.op == 4 && ((e.x & 31) == 24 || (e.x & 31) == 26))) break; } }
    // ---- one instruction: what is known before it -> the PS3's instructions and what is known after it
    auto usual = [&](u32 pc) -> u32 { if (getenv("LIFT_ASIS")) return 0; for (auto& u : game::USUAL) if (u.at == pc) return at(u.to) >= 0 ? u.to : 0; return 0; };
    vector<int> keptIn, keptFrom; vector<u32> copied;  // copies of what goes on the stack (see below)
    vector<Op> buf; int cur = 0; bool emit = false, grew = false;
    struct Source { int b = -1, d = 0; } source[64], loaded[2]; int ring = 0, lastFree = 0; const bool LEAN = getenv("LIFT_PLAIN");  // the word a float (and its second half) was loaded from, while it is the same
    auto E = [&](u32 w) { if (emit) buf.push_back({w, 0, 0}); };
    auto note = [&](const char* s) { if (emit) { count[s]++; } };
    auto bad = [&](const char* s) { if (emit) { count[s]++; auto& v = odd[s]; if (v.size() < 40) v.push_back(ins[cur].at); } };
    auto sprslot = [&](int s) { auto f = spr.find(s); if (f == spr.end()) f = spr.insert({s, int(spr.size())}).first; return ctx::SPR + 4 * f->second; };
    auto step = [&](State& s, int k) {
        cur = k; const u32 w = ins[k].w, pc = ins[k].at; D i(w);
        auto isclean = [&](int r) { return s.clean >> r & 1; };
        auto set = [&](int r, bool c, bool sure = false) { s.known &= ~(1u << r); s.near &= ~(1u << r); s.clean = (s.clean & ~(1u << r)) | u32(c) << r; s.strict = (s.strict & ~(1u << r)) | u32(sure) << r; if (r == 1 && !c) { E(clr(1, 1)); s.clean |= 2; } };
        auto sure = [&](int r) { return s.strict >> r & 1; };
        auto setv = [&](int r, u32 v, bool c) { set(r, c); s.known |= 1u << r; s.val[r] = v; };
        auto need = [&](int r) { if (!isclean(r)) { E(clr(r, r)); note("address cleared"); s.clean |= 1u << r; s.strict |= 1u << r; } };
        // -- floats of ours
        const u32 fr = f_reads(w), fw = f_writes(w), guest = u32(fin[k]) | u32(fout[k]) | fr | fw, wanted = u32(fin[k] >> 32) | u32(fout[k] >> 32); busy = 0;
        auto held = [&] { u32 m = 0; for (int r = 0; r < 32; r++) if (half[r] >= 0) m |= 1u << half[r]; return m; };
        auto putback = [&](int r) { if (half[r] >= 0 && dirty >> r & 1 && wanted >> r & 1) { E(stfd(half[r], ctx::PS1 + 8 * r)); note("second half to memory"); } dirty &= ~(1u << r); };
        auto forget = [&](int r) { half[r] = -1; dirty &= ~(1u << r); };
        auto flush = [&] { if (!emit) return; for (int r = 0; r < 32; r++) { putback(r); half[r] = -1; } };
        auto room = [&](int n) { return emit && __builtin_popcount(~guest) >= n; };
        auto take = [&]() -> int {
            u32 m = ~guest & ~busy & ~held(); int t = -1;
            if (m) t = __builtin_ctz(m); else { m = ~guest & ~busy; if (!m) { bad("no float left"); return 0; } t = __builtin_ctz(m); for (int r = 0; r < 32; r++) if (half[r] == t) { putback(r); half[r] = -1; } }
            busy |= 1u << t; return t;
        };
        // before the game's own float q changes: whoever's second half was the same number gets it elsewhere
        auto leave = [&](int q, int but = -1) {
            if (!emit) return; int t = -1;
            for (int r = 0; r < 32; r++) if (half[r] == q && r != but) {
                if (!(wanted >> r & 1)) { forget(r); continue; }
                if (t < 0 && (~guest & ~busy & ~held())) { t = take(); E(fmr(t, q)); }
                if (t >= 0) half[r] = t; else { putback(r); half[r] = -1; }
            }
        };
        auto H = [&](int r) { if (half[r] < 0) { int t = take(); E(lfd(t, ctx::PS1 + 8 * r)); half[r] = t; dirty &= ~(1u << r); note("second half from memory"); } busy |= 1u << half[r]; return half[r]; };
        auto becomes = [&](int r, int t) { half[r] = t; dirty |= 1u << r; };
        const bool wants = u32(fout[k] >> 32) >> i.d & 1;
        if (emit && (i.op == 18 || i.op == 16 || (i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50)))) flush();
        if (emit && i.op != 4) { if (!save[k] && ps1_writes(w)) forget(i.d); if (!save[k] && fw) leave(i.d); }
        auto trap = [&](const char* why) {
            flush();
            bad(why); if (emit) { traps.push_back({pc, w}); E(mfs(2, 8)); E(st(2, ctx::LR)); E(Df(32, 2, 13, ctx::TRAP)); E(mts(2, 8)); E(Df(14, 2, 0, int(traps.size()) - 1)); E(0x4E800021); E(ld(2, ctx::LR)); E(mts(2, 8)); }
        };
        if (emit) {  // ours holds another number than the game's
            bool n = false; if (i.op == 31) { const bool mem = i.x == 339 || i.x == 467 || i.x == 371 || i.x == 83 || i.x == 146; n = (i.d == 13 && !(i.x == 339 || i.x == 371)) || (!mem && (i.a == 13 || i.b == 13)); }
            else if (i.op >= 20 && i.op <= 29) n = i.d == 13; else if (i.op == 36 || i.op == 37) n = i.d == 13; else if (i.op == 7 || i.op == 8 || (i.op >= 10 && i.op <= 13) || (i.op >= 32 && i.op < 56 && i.op & 1 && i.op != 47) || (i.op == 15)) n = i.a == 13;
            if (n) bad("r13 as a number");
        }
        // about 1 / b or 1 / root of b, to the last bit as the Wii's processor gives it
        // (in registers nobody needs at the time, where there are some: then none has to be put away. again: a product that follows
        // wants the number with 25 bits, so that one is made as well, next to it)
        auto estimate = [&](bool root, int d, int b, bool rounded, bool again = false) {
            E(stfd(b, ctx::EST));
            vector<u32> c; if (root) c.assign(std::begin(ESTIMATE_ROOT_CODE), std::end(ESTIMATE_ROOT_CODE)); else c.assign(std::begin(ESTIMATE_RES_CODE), std::end(ESTIMATE_RES_CODE));
            int to[32]; u32 free = 0; for (int r = 0; r < 32; r++) to[r] = r;
            if (emit) { u32 spare = lose[k] & ~(copied.empty() ? 0 : copied[k]); for (auto& e : source) if (e.b >= 0) spare &= ~(1u << e.b); for (auto& e : loaded) if (e.b >= 0) spare &= ~(1u << e.b);
                free = spare & 0x78u; spare &= 0x1F80u; for (int r = 3; r <= 6; r++) if (!(free >> r & 1) && spare) { to[r] = __builtin_ctz(spare); spare &= spare - 1; } }
            auto field = [&](u32 v, int at) { return (v & ~(31u << at)) | u32(to[v >> at & 31]) << at; };
            for (size_t n = 0; n < c.size(); n++) { u32 v = c[n]; const u32 op = v >> 26, x = v >> 1 & 1023; const bool home = (op == 62 || op == 58) && (v & 0xFFFC) != u32(ctx::EST & 0xFFFC);
                if (home) { const int r = v >> 21 & 31; if (to[r] == r && !(free >> r & 1)) E(v); continue; }
                if (op == 62 || op == 58) v = field(v, 21);
                else if (op == 31 && (x == 19 || x == 144)) v = field(v, 21);
                else if (op == 31 && (x == 32 || x == 0)) v = field(field(v, 16), 11);
                else if (op == 31 && x == 58) v = field(field(v, 21), 16);
                else if (op == 31) v = field(field(field(v, 21), 16), 11);
                else if (op == 10 || op == 11) v = field(v, 16);
                else if (op == 14 || op == 15 || op == 32 || op == 30 || op == 21 || op == 24 || op == 25) v = field(field(v, 21), 16);
                else if (op != 16 && op != 18) bad("the estimate's code has something new");
                E(v); if (op == 62 && again) { const u32 r = to[3]; E(21u << 26 | r << 21 | 2u << 16 | 4u << 6 | 4u << 1); E(field(field(0x78630124u, 21), 16)); E(31u << 26 | r << 21 | r << 16 | 2u << 11 | 266u << 1); E(62u << 26 | r << 21 | 13u << 16 | u32(ctx::EST + 40 & 0xFFFC)); } }
            E(lfd(d, ctx::EST)); if (rounded) E(Xf(63, d, 0, d, 12)); };
        auto far = [&](unsigned a, int d) { d += a == 13 ? SDA_OFF : a == 2 ? SDA2_OFF : 0; return (a == 13 || a == 2) && (d > 32767 - 8 || d < -32768); };
        auto uses2 = [&](unsigned r) { if (r == 2) { if (SDA2_OFF > 32767) { E(Df(15, 2, 13, 1)); E(Df(14, 2, 2, SDA2_OFF - 65536)); } else E(Df(14, 2, 13, SDA2_OFF)); } };
        // where a store or load of the form d(rA) goes: returns the base register and changes the offset
        auto base = [&](unsigned a, int& d) -> int {
            if (a == 13 || a == 2) { d += a == 13 ? SDA_OFF : SDA2_OFF; if (d > 32767 - 8) { E(Df(15, 2, 13, 1)); d -= 65536; return 2; } if (d < -32768) { E(Df(15, 2, 13, -1)); d += 65536; return 2; } return 13; }
            if (a == 0) { bad("absolute address"); return 0; }
            if (a != 1) need(a);
            return a;
        };
        auto single = [&](int d) { if (emit) { if (wants) becomes(d, d); else forget(d); } (void)live; };
        // floats go to the graphics fifo as whole numbers: it is packed, and a PS3 stops at a float that is not at a multiple of 4
        auto place = [&] { if (!emit) return; fifo_now = true; if (!r2fifo) { E(Df(32, 2, 13, ctx::FIFO)); r2fifo = true; fifo_at = 0; } };
        // Through a register nobody needs just now. A PS3 waits 40 steps for what was only just written: a float that came
        // from memory and is there still goes over as it is, and the others have a row of places, so that many are written
        // before the first is read (order.cpp).
        auto floats = [&](int n) { if (!emit) return; const u32 taken = glive[k] | (copied.empty() ? 0 : copied[k]) | g_moves(w, false) | g_moves(w, true) | 1u << 1 | 1u << 2 | 1u << 13; u32 spare = ~taken; for (auto& e : source) if (e.b >= 0) spare &= ~(1u << e.b);
            int from[2]; for (int q = 0; q < n; q++) { from[q] = -1; if (source[i.d + 32 * q].b >= 0 && spare && !LEAN) continue; from[q] = ring; ring = (ring + 1) % 16; }
            if (from[0] >= 0) E(Df(52, i.d, 13, ctx::FLOATS + 4 * from[0]));
            if (n > 1 && from[1] >= 0) { if (room(2)) E(Df(52, H(i.d), 13, ctx::FLOATS + 4 * from[1])); else { putback(i.d); half[i.d] = -1; E(stfd(i.d, ctx::SPILL + 16)); E(lfd(i.d, ctx::PS1 + 8 * i.d)); E(Df(52, i.d, 13, ctx::FLOATS + 4 * from[1])); E(lfd(i.d, ctx::SPILL + 16)); } }
            if (!spare) E(st(31, ctx::SPILL + 8)); place();
            for (int q = 0; q < n; q++) { int t = 31; if (spare) { u32 m = spare & (~0u << lastFree); if (!m) m = spare; t = __builtin_ctz(m); lastFree = (t + 1) % 32; }
                const Source& o = source[i.d + 32 * q]; E(from[q] >= 0 ? Df(32, t, 13, ctx::FLOATS + 4 * from[q]) : Df(32, t, o.b, o.d)); E(Df(36, t, 2, fifo_at + 4 * q)); if (from[q] < 0) note("float to the fifo from memory"); }
            if (!spare) { E(ld(31, ctx::SPILL + 8)); note("no register free"); } fifo_at += 4 * n; note("graphics fifo floats"); };
        auto fifo = [&](unsigned a, int d) { return a && s.known >> a & 1 && (s.val[a] + d & 0xFFFFFF00u) == 0xCC008000u; };
        // the hardware's registers, and memory as seen without the cache: neither is at these addresses on a PS3
        auto close = [&](unsigned r) { return r != 2 && r != 13 && (s.near >> r & 1 || (s.known >> r & 1 && s.val[r] >> 25 == 0xCC000000u >> 25)); };
        if (((i.op >= 32 && i.op < 62) || (i.op == 31 && (i.x & 31) == 23)) && i.op != 59 && i.op != 46 && i.op != 47 && i.a > 2 && i.a != 13 && !((s.known | s.near) >> i.a & 1))
            if (u32 v = upper(k, i.a)) { s.known |= 1u << i.a; s.val[i.a] = v; }
        // a variable at a fixed address, and whether it holds a hardware register's
        auto fixed = [&](unsigned a, int d) -> u32 { return a == 13 ? game::SDA + d : a == 2 ? game::SDA2 + d : a && s.known >> a & 1 ? s.val[a] + d : 0; };
        auto holds = [&](u32 e) { return e && (keeps.count(e) || (e >= game::MEM1 && e + 4 <= game::IMAGE_END && !(e & 3) && word(e) >> 25 == 0xCC000000u >> 25)); };
        // a calculation with a hardware address in it
        int sum_to = -1;
        if (i.op == 14 && i.a && close(i.a)) sum_to = i.d; else if (i.op == 15 && i.a && (close(i.a) || (!(s.known >> i.a & 1) && (w & 0xFFFF) >= 0xCC00 && (w & 0xFFFF) < 0xCE00))) sum_to = i.d;
        else if ((i.op == 24 && close(i.d)) || (i.op == 31 && i.x == 444 && (close(i.d) || close(i.b)))) sum_to = i.a; else if (i.op == 31 && (i.x & 511) == 266 && (close(i.a) || close(i.b))) sum_to = i.d;
        struct After { State& s; int& r; ~After() { if (r >= 0 && r != 1 && r != 2 && r != 13 && !(s.known >> r & 1)) s.near |= 1u << r; } } after{s, sum_to};
        auto hw = [&](unsigned a, int d) { if (a && s.near >> a & 1) return true; if (!a || !(s.known >> a & 1) || fifo(a, d)) return false; u32 e = s.val[a] + d; return e >> 25 == 0xCC000000u >> 25 || (e >= 0xC0000000u && e < 0xC1800000u) || (e >= 0xD0000000u && e < 0xD4000000u); };
        auto hwtrap = [&](unsigned a) { if (a != 1 && a != 2 && a != 13) need(a); if (emit) hardware.insert(pc); trap("hardware register"); };
        const bool nowhere = asks.to && game::unsure(pc) && i.a && i.a != 1 && i.a != 2 && i.a != 13 && !(s.known >> i.a & 1);
        auto lt = [&](int r, int x, int rc) { (void)x; if (rc) E(test(r)); };
        const bool who = asks.to && game::wants_caller(pc);
        if (who && !((i.op == 32 && (i.imm & 3) == 0) || (i.op == 31 && i.x == 339 && ((w >> 16 & 31) | (w >> 6 & 0x3E0)) == 8))) bad("a caller asked for elsewhere: another plug-in");

        if (emit && !fast.empty()) {
            // Where ours is also one that lets interrupts in, that one is called when an interrupt waits.
            auto h = fast.find(pc); if (h != fast.end()) {
                auto k = hle.find(pc); if (k != hle.end()) { E(Df(32, 2, 13, ctx::PEND)); E(0x2C020000); E(0x41820000 | 20); E(Df(32, 2, 13, ctx::HLE)); E(mts(2, 9)); E(Df(14, 2, 0, k->second)); E(0x4E800420); }
                E(Df(32, 2, 13, ctx::FAST)); E(mts(2, 9)); E(Df(14, 2, 0, 8 * h->second)); E(0x4E800420); note("our small function"); }
            for (uint32_t a : game::CACHE) if (pc == a) { E(0x4E800020); note("cache routine"); }
            if (pc == game::ROOT) { E(63u << 26 | 1u << 21 | 1u << 11 | 22u << 1); E(0x4E800020); note("square root"); }
        }
        if (emit) if (auto h = big.find(pc); h != big.end()) { E(0x7D8802A6); E(Df(32, 2, 13, ctx::BIG)); E(mts(2, 9)); E(Df(14, 2, 0, 8 * h->second)); E(0x4E800421); E(0x7D8803A6); note("our function, or the game's"); }
        if (emit) if (auto h = loops.find(pc); h != loops.end()) {
            E(Df(32, 2, 13, ctx::LOOP)); E(mts(2, 9)); E(Df(14, 2, 0, 8 * h->second)); E(0x4E800421);
            int way = 0; for (u32 to : game::LOOP_TO[h->second]) { E(Df(11, 0, 3, ++way)); E(0x40820008); buf.push_back({0x48000000u, to, 1}); } note("our turns of a loop"); }
        if (emit) if (auto h = hooks.find(pc); h != hooks.end()) {
            for (int r = 0; r < 7; r++) E(mr(3 + r, 25 + r)); E(mr(10, 1)); E(Df(32, 2, 13, ctx::HOOK)); E(mts(2, 9)); E(Df(14, 2, 0, 8 * h->second)); E(0x4E800421);
            int way = 0; for (u32 to : game::HOOK_TO[h->second]) { if (!to) break; E(Df(11, 0, 3, ++way)); E(0x40820008); buf.push_back({0x48000000u, to, 1}); }
            for (int r = 0; r < 5; r++) { const int from = game::HOOK_BACK[h->second][r]; E(from ? mr(3 + r, from) : Df(14, 3 + r, 0, 0)); } note("our piece of a function"); }
        if (emit) { auto h = hle.find(pc); if (h != hle.end() && !fast.count(pc)) { E(Df(32, 2, 13, ctx::HLE)); E(mts(2, 9)); E(Df(14, 2, 0, h->second)); E(0x4E800420); note("our function"); }
            h = waits.find(pc); if (h != waits.end()) { E(Df(32, 2, 13, ctx::HLE)); E(mts(2, 9)); E(Df(14, 2, 0, h->second)); E(0x4E800420); note("a loop that waits"); }
            h = soft.find(pc); if (h != soft.end()) { E(Df(32, 2, 13, ctx::PEND)); E(0x2C020000); E(0x41820000 | 20); E(Df(32, 2, 13, ctx::HLE)); E(mts(2, 9)); E(Df(14, 2, 0, h->second)); E(0x4E800420); note("our function, when something waits"); } }

        // the sine and the cosine of a 256th part of a turn, out of the game's own table: it sends the number through memory three
        // times, where a PS3 waits each time. From 65536 on, and for what is no number, the game's own way behind this
        for (int q = 0; q < 2; q++) if (pc == game::SINE_COSINE[q] && !getenv("LIFT_NO_SINE")) {
            const int one = SDA2_OFF + game::SINE_LIMIT, x = q ? 1 : 3, part = q ? 2 : 4; std::vector<u32> o;
            o.push_back(63u << 26 | u32(x) << 21 | 1u << 11 | 264u << 1);                                   // fabs x,f1
            o.push_back(Df(48, 0, 13, one)); o.push_back(63u << 26 | u32(x) << 16); const size_t jump = o.size(); o.push_back(0);
            o.push_back(63u << 26 | 2u << 21 | u32(x) << 11 | 815u << 1); o.push_back(Df(54, 2, 13, ctx::T0));
            o.push_back(63u << 26 | 2u << 21 | 2u << 11 | 846u << 1); o.push_back(59u << 26 | u32(part) << 21 | u32(x) << 16 | 2u << 11 | 20u << 1);
            o.push_back(Df(14, 4, 0, 0)); o.push_back(25u << 26 | 4u << 21 | 4u << 16 | game::SINE_TABLE >> 16); o.push_back(24u << 26 | 4u << 21 | 4u << 16 | (game::SINE_TABLE & 0xFFFF));
            o.push_back(Df(32, 0, 13, ctx::T0 + 4)); o.push_back(21u << 26 | 0u << 21 | 3u << 16 | 4u << 11 | 20u << 6 | 27u << 1); o.push_back(31u << 26 | 3u << 21 | 3u << 16 | 4u << 11 | 266u << 1);
            if (q) { o.push_back(Df(48, 1, 3, 12)); o.push_back(Df(48, 0, 3, 4)); o.push_back(59u << 26 | 1u << 21 | 2u << 16 | 1u << 6 | 25u << 1); o.push_back(59u << 26 | 1u << 21 | 0u << 16 | 1u << 11 | 21u << 1); }
            else { o.push_back(Df(48, 3, 3, 8)); o.push_back(Df(48, 2, 3, 0)); o.push_back(59u << 26 | 0u << 21 | 4u << 16 | 3u << 6 | 25u << 1); o.push_back(59u << 26 | 0u << 21 | 2u << 16 | 0u << 11 | 21u << 1);
                   o.push_back(63u << 26 | 4u << 21 | 0u << 11 | 40u << 1); o.push_back(63u << 26 | 1u << 21 | 1u << 16 | 4u << 11 | 0u << 6 | 23u << 1); }
            o.push_back(stfd(1, ctx::PS1 + 8)); o.push_back(0x4E800020); o[jump] = 0x40800000u | u32(4 * (o.size() - jump)); for (u32 v : o) E(v); note("sine or cosine at once");
        }

        // what is needed soon after this place and always lies where it lies (soon.h, found by tools/codeahead.cpp)
        if (emit && ins[k].leader && !soon.empty()) for (auto e = soon.lower_bound(pc); e != soon.end() && e->first == pc; ++e) {
            if (e->second.second) { if (at(e->second.first) < 0) continue; buf.push_back({Df(15, 2, 0, 0), e->second.first, 3}); buf.push_back({24u << 26 | 2u << 21 | 2u << 16, e->second.first, 4}); }
            else { const int d = int(e->second.first - game::R13), hi = (d + 0x8000) >> 16; if (hi) { E(Df(15, 2, 13, hi)); E(Df(14, 2, 2, int(int16_t(d)))); } else E(Df(14, 2, 13, d)); }
            E(31u << 26 | 2u << 11 | 278u << 1); note("asked for by place");
        }
        if (emit) for (auto& h : game::AHEAD) if (h.at == pc) {
            // every step leaves the address whole: the registers may hold more than 32 bits
            need(h.reg); if (h.index) need(h.index); int d = h.offset;
            if (h.index) { E(31u << 26 | 2u << 21 | unsigned(h.reg) << 16 | unsigned(h.index) << 11 | 266u << 1); E(clr(2, 2)); }
            const int from = h.index ? 2 : h.reg;
            if (h.follow) { E(Df(32, 2, from, d)); d = 0; }
            if (int first = d + h.near; first || !h.follow) E(Df(14, 2, h.follow ? 2 : from, first));
            E(31u << 26 | 2u << 11 | 278u << 1); if (h.far) { E(Df(14, 2, 2, h.far - h.near)); E(31u << 26 | 2u << 11 | 278u << 1); }
            note("the next one asked for");
        }
        // the address this load had at its next visits in the last picture (chains.h): r2 goes through the list, x is free here
        if (emit && !chains.empty()) if (auto h = chains.find(pc); h != chains.end()) {
            const bool byReg = i.op == 31; int off = byReg ? 0 : i.op >= 56 ? int(w << 20) >> 20 : i.imm; u32 m = lose[k] & ~(copied.empty() || lose[k] == 1u << i.d ? 0 : copied[k]);
            for (auto& e : source) if (e.b >= 0) m &= ~(1u << e.b); for (auto& e : loaded) if (e.b >= 0) m &= ~(1u << e.b);
            if (!m || !i.a || i.a == 1 || i.a == 2 || i.a == 13) note("no way to remember this one's addresses");
            else { const int x = __builtin_ctz(m), slot = ctx::CHAIN + 4 * h->second.first; need(i.a); if (byReg) need(i.b);
                if (byReg && !x) { note("no way to remember this one's addresses"); }
                else { E(Df(32, 2, 13, slot));
                    if (byReg) { E(31u << 26 | u32(x) << 21 | u32(i.a) << 16 | u32(i.b) << 11 | 266u << 1); E(Df(36, x, 2, 0)); } else E(Df(36, i.a, 2, 0));
                    E(Df(32, x, 2, 4 * h->second.second)); E(Df(14, 2, 2, 4)); E(21u << 26 | 2u << 21 | 2u << 16 | 20u << 6 | 18u << 1); E(Df(36, 2, 13, slot));
                    if (off) E(Df(14, 2, 0, off)); E(31u << 26 | (off ? 2u : 0u) << 16 | u32(x) << 11 | 278u << 1); note("asked for as in the last picture"); } }
        }
        // and what lies at a fixed distance from what this one loads (ahead.h, found by tools/ahead.cpp in recorded play)
        if (emit && !ahead.empty()) if (auto h = ahead.find(pc); h != ahead.end()) {
            const bool byImm = (i.op >= 32 && i.op <= 35) || (i.op >= 40 && i.op <= 43) || (i.op >= 48 && i.op <= 51) || i.op == 56 || i.op == 57, byReg = i.op == 31 && (i.x == 23 || i.x == 87 || i.x == 279 || i.x == 343 || i.x == 535 || i.x == 599);
            if ((!byImm && !byReg) || !i.a || i.a == 1 || i.a == 2 || i.a == 13) bad("asked for ahead at something that is no load");
            else {
                const int at = !byImm ? 0 : i.op >= 56 ? int(w << 20) >> 20 : i.imm; int from = i.a, was = 0;
                need(i.a); if (byReg) { need(i.b); E(31u << 26 | 2u << 21 | u32(i.a) << 16 | u32(i.b) << 11 | 266u << 1); E(clr(2, 2)); from = 2; }
                for (int by : h->second) {   // one after the other, each from the register if that reaches
                    const int d = from == 2 ? by - was : at + by; if (d > 32767 || d < -32768) { bad("asked for ahead too far away"); continue; }
                    E(Df(14, 2, from, d)); was = by; E(31u << 26 | 2u << 11 | 278u << 1); note("asked for by distance");
                }
            }
        }

        if (lent[k] > 0) for (int n = 0; n < (lent[k] & 15); n++) E(stfd(14 + n, ctx::LENT + 64 * (lent[k] >> 4) + 8 * n));
        if (lent[k] < 0) for (int n = 0; n < (-lent[k] & 15); n++) E(lfd(14 + n, ctx::LENT + 64 * (-lent[k] >> 4) + 8 * n));
        if (pc == game::REAL_MODE) { if (w != 0x5463003Eu && w != 0x546300BEu) bad("the switch of the processor's mode is elsewhere"); E(0x4E800020); note("address translation left alone"); }

        switch (i.op) {
        case 3: E(w); break;  // twi
        case 7: E(w); set(i.d, false); break;
        case 8: E(extsw(2, i.a)); E(Df(8, i.d, 2, i.imm)); set(i.d, false); note("carry"); break;
        case 12: case 13: E(extsw(2, i.a)); E(Df(12, i.d, 2, i.imm)); set(i.d, false); if (i.op == 13) E(test(i.d)); note("carry"); break;
        case 10: case 11: if (w >> 21 & 1) bad("64-bit compare"); E(w); break;
        case 14:
            if (i.d == 2 || i.d == 13) { note("base register kept"); break; }
            if (pc == game::STACK_END_AT) {
                static_assert((game::STACK_END & 0xFFFFu) < 0x8000u && game::STACK_END >= ctx::AT + ctx::SIZE);
                if (i.a != i.d || !(s.known >> i.a & 1) || s.val[i.a] + i.imm != game::WII_STACK_END) bad("the end of the stack is made elsewhere");
                E(Df(14, i.d, i.a, int(game::STACK_END - s.val[i.a]))); setv(i.d, game::STACK_END, false); note("end of the stack"); break;
            }
            if (!i.a) { E(w); setv(i.d, i.imm, true); if (i.imm >= 0) s.strict |= 1u << i.d; }
            else if (i.a == 2) { int d = i.imm + SDA2_OFF; if (d > 32767) { E(Df(15, 2, 13, 1)); E(Df(14, i.d, 2, d - 65536)); } else E(Df(14, i.d, 13, d)); setv(i.d, game::SDA2 + i.imm, true); }
            else if (i.a == 13) { int d = i.imm + SDA_OFF; if (d < -32768) { E(Df(15, 2, 13, -1)); E(Df(14, i.d, 2, d + 65536)); } else E(Df(14, i.d, 13, d)); setv(i.d, game::SDA + i.imm, true); }
            else { bool c = isclean(i.a), kn = s.known >> i.a & 1; u32 v = s.val[i.a] + i.imm; E(w); if (kn) setv(i.d, v, c); else set(i.d, c); }
            break;
        case 15: if (auto q = callers.find(pc); q != callers.end()) { if (emit) buf.push_back({w & 0xFFFF0000u, q->second, 5}); set(i.d, true, true); break; }
            if (i.d == 2 || i.d == 13) { note("base register kept"); break; }
            uses2(i.a);
            if (!i.a && u32(i.imm) << 16 == game::WII_LOCKED_CACHE) { bool uses = false; for (auto& u : game::LOCKED_CACHE_USERS) uses |= pc >= u.from && pc < u.to; if (uses) { E(Df(15, i.d, 0, int(game::LOCKED_CACHE >> 16) - 0x10000)); setv(i.d, game::LOCKED_CACHE, false); note("locked cache"); break; } }
            if (!i.a) { E(w); setv(i.d, u32(i.imm) << 16, i.imm >= 0); }
            else { bool kn = s.known >> i.a & 1; u32 v = s.val[i.a] + (u32(i.imm) << 16); E(w); if (kn) setv(i.d, v, false); else set(i.d, false); }
            break;
        case 16: { if (target[k] < 0) { trap("branch out of the code"); break; } if (emit) buf.push_back({w & 0xFFFF0003u & ~2u, ins[target[k]].at, 2}); break; }
        case 18: { if (target[k] < 0) { trap("branch out of the code"); break; } if (emit) buf.push_back({0x48000000u | (w & 1), ins[target[k]].at, 1}); break; }
        case 17: note("system call dropped"); break;
        case 19:
            if (i.x == 16 && !i.rc) E(w);
            else if (i.x == 16) { E(mfs(2, 8)); E(Df(15, 2, 2, game::WHERE >> 16)); E(Df(32, 2, 2, 0)); E(mts(2, 8)); E(w); note("jump looked up"); }
            else if (i.x == 528 && k && !ins[k].leader && ins[k - 1].at == pc - 4 && (ins[k - 1].w & 0xFC1FFFFFu) == 0x7C0903A6u && (w == 0x4E800421u || w == 0x4E800420u)) {
                if (const u32 to = usual(pc); to && emit) { E(0x409E0000u | 12); buf.push_back({0x48000001u, to, 1}); E(0x48000000u | 8); note("straight to the usual one"); } E(w); }
            else if (i.x == 528 && listed(pc)) {  // in a mod's own code: the register may still hold what the last jump by it has looked up
                E(Df(36, 0, 13, ctx::T0)); E(mfs(2, 9)); E(0x7C000026u); E(Df(36, 0, 13, ctx::T0 + 4)); E(0x2C020000u); E(0x4080000Cu); E(Df(15, 2, 2, game::WHERE >> 16)); E(Df(32, 2, 2, 0)); E(mts(2, 9)); E(Df(32, 2, 13, ctx::T0 + 4)); E(0x7C4FF120u); E(Df(32, 0, 13, ctx::T0)); E(w); note("jump looked up unless it is"); }
            else if (i.x == 528) { E(mfs(2, 9)); E(Df(15, 2, 2, game::WHERE >> 16)); E(Df(32, 2, 2, 0)); E(mts(2, 9)); E(w); note("jump looked up"); }
            else if (i.x == 50) trap("rfi");
            else E(w);
            break;
        case 20: if (i.rc) { E(w & ~1u); E(test(i.a)); } else E(w); set(i.a, false); break;
        case 21: case 23: { unsigned mb = i.c, me = w >> 1 & 31; uses2(i.d); if (i.d == 2) bad("r2 rotated");
            { { const bool kn = i.op == 21 && s.known >> i.d & 1; const u32 v0 = s.val[i.d], ro = i.b ? v0 << i.b | v0 >> (32 - i.b) : v0, m = mb <= me ? (~0u >> mb) & (~0u << (31 - me)) : (~0u >> mb) | (~0u << (31 - me)); E(w & ~1u); set(i.a, mb <= me, mb <= me); if (kn) { s.known |= 1u << i.a; s.val[i.a] = ro & m; } if (i.rc) E(test(i.a)); } } break; }
        case 24: case 25: case 26: case 27: { if (auto q = callers.find(pc); q != callers.end()) { if (emit) buf.push_back({w & 0xFFFF0000u, q->second, 6}); set(i.a, true, true); note("compared with who has called"); break; } bool c = isclean(i.d), kn = s.known >> i.d & 1; u32 im16 = w & 0xFFFF, v = s.val[i.d];
            if (i.a == 2 || i.a == 13) { note("base register kept"); break; }
            if (w == 0x60000000u) { E(w); break; }
            if (i.d == 2) bad("r2 in a calculation");
            E(w); v = i.op == 24 ? v | im16 : i.op == 25 ? v | im16 << 16 : i.op == 26 ? v ^ im16 : v ^ im16 << 16; if (kn) setv(i.a, v, c); else set(i.a, c); break; }
        case 28: E(w); set(i.a, true, true); break;
        case 29: E(w); set(i.a, true, true); if (w & 0x8000) E(test(i.a)); break;
        case 32: case 33: case 34: case 35: case 40: case 41: case 42: case 43: case 48: case 49: case 50: case 51: {
            if (who) { hwtrap(i.a); set(i.d, true, true); break; }
            if (nowhere) { hwtrap(i.a); if (i.op & 1) { set(i.a, true, true); sum_to = i.a; } if (i.op < 48) set(i.d, true, true); else if (i.op < 50) single(i.d); break; }
            if (hw(i.a, i.imm)) { hwtrap(i.a); if (i.op & 1) { set(i.a, true, true); sum_to = i.a; } if (i.op < 48) set(i.d, true, true); break; }
            bool up = i.op & 1, fl = i.op >= 48; int d = i.imm; bool skip = !fl && (i.d == 2 || i.d == 13); if (skip) { note("base register kept"); break; }
            const bool lha = i.op == 42 || i.op == 43;
            if (i.op == 32 && came.count(pc)) { const u32 v = came[pc]; E(Df(15, i.d, 0, int16_t(v >> 16))); E(0x60000000u | i.d << 21 | i.d << 16 | (v & 0xFFFF)); setv(i.d, v, false); break; }
            if (i.op == 32 && !keptFrom.empty() && keptFrom[k]) { E(clr(i.d, keptFrom[k])); set(i.d, true, true); note("read back from a register"); break; }
            // a plug-in looks at the game's code, to find out which game it is in: where the address of our code lies now, it gets what was there
            if (i.op == 32 && ((pc >= asks.from && pc < asks.to) || inPack(pc)) && fixed(i.a, d) && at(fixed(i.a, d)) >= 0 && entries.count(fixed(i.a, d))) { const u32 v = game::be32(&mem[fixed(i.a, d) - game::MEM1]); E(Df(15, i.d, 0, int16_t(v >> 16))); E(0x60000000u | i.d << 21 | i.d << 16 | (v & 0xFFFF)); setv(i.d, v, false); note("code that a plug-in looks at"); break; }
            int b = base(i.a, d); E(Df(lha ? i.op - 2 : i.op, i.d, b, d)); if (lha) E(Xf(31, i.d, i.d, 0, 922)); if (up) { bool c = isclean(i.a); u32 kn = s.known >> i.a & 1, v = s.val[i.a] + d; set(i.a, c); if (kn) { s.known |= 1u << i.a; s.val[i.a] = v; } }
            if (!fl) { bool h = i.op == 32 && holds(fixed(i.a, i.imm)); set(i.d, true, i.op < 42); if (h) s.near |= 1u << i.d; } else if (i.op < 50) { single(i.d); if (emit && !up && b != 2) loaded[0] = loaded[1] = {b, d}; } break; }
        case 36: case 37: case 38: case 39: case 44: case 45: case 52: case 53: case 54: case 55: {
            int d = i.imm; bool up = i.op & 1;
            if (nowhere) { hwtrap(i.a); if (up) { set(i.a, true, true); sum_to = i.a; } break; }
            if (fifo(i.a, d) && i.op == 54) bad("double to the fifo");
            if (fifo(i.a, d) && i.op == 52) { floats(1); break; }
            if (fifo(i.a, d)) { const int plain = up && i.op < 56 ? i.op & ~1 : i.op; int n = plain == 38 ? 1 : plain == 44 ? 2 : 4; if (up) { E(Df(14, i.a, i.a, d)); s.val[i.a] += d; } if (i.d == 2 && i.op < 48) bad("r2 stored"); if (emit) { place(); E(Df(plain, i.d, 2, fifo_at)); fifo_at += n; } note("graphics fifo"); break; }
            if (hw(i.a, d)) { hwtrap(i.a); if (up) { set(i.a, true, true); sum_to = i.a; } break; }
            if (i.op == 36 && close(i.d)) if (u32 e = fixed(i.a, d)) grew |= keeps.insert(e).second;
            if (i.op < 48 && i.d == 2) { if (i.a == 2 || up) bad("r2 stored"); int b = base(i.a, d); uses2(2); E(Df(i.op, 2, b, d)); break; }
            if (i.op == 36 && !keptIn.empty() && keptIn[k]) E(31u << 26 | i.d << 21 | unsigned(keptIn[k]) << 16 | i.d << 11 | 444u << 1);
            int b = base(i.a, d); E(Df(i.op, i.d, b, d)); if (up) { bool c = isclean(i.a); u32 kn = s.known >> i.a & 1, v = s.val[i.a] + d; set(i.a, c); if (kn) { s.known |= 1u << i.a; s.val[i.a] = v; } } break; }
        case 46: { int d = i.imm, b = base(i.a, d); for (int r = int(i.d); r < 32; r++) if (r != b) E(Df(32, r, b, d + 4 * (r - int(i.d)))); if (b >= int(i.d)) E(Df(32, b, b, d + 4 * (b - int(i.d)))); for (int r = i.d; r < 32; r++) set(r, true, true); break; }
        case 47: { int d = i.imm, b = base(i.a, d); if (i.d <= 2) uses2(2); for (int r = int(i.d); r < 32; r++) E(Df(36, r, b, d + 4 * (r - int(i.d)))); break; }
        case 56: case 57: case 60: case 61: {
            int d = int(w << 20) >> 20, g = w >> 12 & 7, one = w >> 15 & 1; bool up = i.op & 1, ldq = i.op < 60;
            if (save[k]) { if (ldq) { if (emit) forget(i.d); } else if (emit) putback(i.d); E(ldq ? Df(58, 2, 1, d) : ld(2, ctx::PS1 + 8 * i.d)); E(ldq ? st(2, ctx::PS1 + 8 * i.d) : Df(62, 2, 1, d)); note("whole float kept"); break; }
            const u32 fmt = s.gknown >> g & 1 ? s.gval[g] : packed_fixed[g];  // the lower half: storing, the upper one: loading
            const int form = fmt == ~0u ? -1 : int(fmt >> (ldq ? 16 : 0) & 7), scale = fmt == ~0u ? 0 : int(fmt >> (ldq ? 24 : 8) & 63);
            if (g && fmt != ~0u && form && form < 4) bad("an odd format");
            if (g && fmt == ~0u) bad("format followed in vain"); else if (g && emit && !room(scale && !ldq ? 5 : 4)) { bad("no room"); if (getenv("LIFT_ROOM")) printf("%08X free %d guest %08X fin %016llx fout %016llx\n", pc, __builtin_popcount(~guest), guest, (unsigned long long)fin[k], (unsigned long long)fout[k]); }
            if (g && form >= 4 && (!scale || scale == 63 || scale_slot(scale) >= 0) && !hw(i.a, d) && !fifo(i.a, d) && !far(i.a, d) && (!emit || room(scale && !ldq ? 5 : 4))) {
                int b = base(i.a, d); const int step = form & 1 ? 2 : 1;
                if (ldq) {
                    auto one_of = [&](int n, int to, int slot) { E(Df(form & 1 ? 40 : 34, 2, b, d + n * step)); if (form >= 6) E(Xf(31, 2, 2, 0, form == 6 ? 954 : 922)); E(st(2, slot)); (void)to; };
                    if (emit) {
                        int t = -1; if (wants) t = take();
                        one_of(0, i.d, ctx::SPILL); if (wants && !one) one_of(1, t, ctx::SPILL + 8);
                        E(lfd(i.d, ctx::SPILL)); if (wants) E(one ? Df(48, t, 13, ctx::ONE) : lfd(t, ctx::SPILL + 8));
                        E(Xf(63, i.d, 0, i.d, 846)); if (wants) { if (!one) E(Xf(63, t, 0, t, 846)); becomes(i.d, t); }
                        if (scale) { int q = take(); E(Df(48, q, 13, scale == 63 ? ctx::DYN + 8 * g : ctx::SCALE + 4 * scale_slot(scale))); E(Af(59, i.d, i.d, 0, q, 25)); if (wants && !one) E(Af(59, t, t, 0, q, 25)); }
                    }
                } else if (emit) {
                    const int L = ctx::LIMIT + 8 * (form - 4), a = take(), z = take();
                    for (int n = 0; n < (one ? 1 : 2); n++) {
                        int from = n ? H(i.d) : int(i.d); int big = -1;
                        if (scale) { big = take(); E(Df(48, big, 13, scale == 63 ? ctx::DYN + 8 * g + 4 : ctx::UPSCALE + 4 * scale_slot(scale))); E(Af(63, big, from, 0, big, 25)); from = big; }
                        E(Df(48, z, 13, L)); E(Af(63, a, z, from, 0, 20)); E(Af(63, a, a, z, from, 23));           // the smaller (what is no number: the limit)
                        E(Df(48, z, 13, L + 4)); { int q = take(); E(Af(63, q, a, z, 0, 20)); E(Af(63, a, q, z, a, 23)); busy &= ~(1u << q); }
                        E(Xf(63, a, 0, a, 15)); E(stfd(a, ctx::SPILL + 8 * n)); if (big >= 0) busy &= ~(1u << big);
                    }
                    for (int n = 0; n < (one ? 1 : 2); n++) { E(Df(32, 2, 13, ctx::SPILL + 8 * n + 4)); E(Df(form & 1 ? 44 : 38, 2, b, d + n * step)); }
                }
                if (up) { E(Df(14, i.a, i.a, d)); s.known &= ~(1u << i.a); }
                note(ldq ? "packed load made" : "packed store made"); break;
            }
            if (g) { if (!ldq && fifo(i.a, d)) bad("packed store to the fifo"); if (hw(i.a, d)) bad("pair to the hardware"); if (i.a != 1 && i.a != 2 && i.a != 13) need(i.a); trap(ldq ? "packed load" : "packed store"); if (up) set(i.a, true); break; }
            if (!ldq && fifo(i.a, d)) {
                floats(one ? 1 : 2); break; }
            if (hw(i.a, d)) bad("pair to the hardware"); int b = base(i.a, d);
            if (emit && ldq && !up && b != 2) { loaded[0] = {b, d}; if (!one) loaded[1] = {b, d + 4}; }
            if (emit && ldq && !wants) E(Df(48, i.d, b, d));
            else if (ldq && room(2)) { int t = take(); E(one ? Df(48, t, 13, ctx::ONE) : Df(48, t, b, d + 4)); E(Df(48, i.d, b, d)); becomes(i.d, t); }
            else if (!ldq && (one || room(2))) { E(Df(52, i.d, b, d)); if (!one) E(Df(52, H(i.d), b, d + 4)); }
            else if (ldq) { if (one) { E(Df(48, i.d, 13, ctx::ONE)); E(stfd(i.d, ctx::PS1 + 8 * i.d)); } else { E(Df(48, i.d, b, d + 4)); E(stfd(i.d, ctx::PS1 + 8 * i.d)); } E(Df(48, i.d, b, d)); }
            else { if (emit) { putback(i.d); half[i.d] = -1; } E(Df(52, i.d, b, d)); if (!one) { E(stfd(i.d, ctx::SPILL)); E(lfd(i.d, ctx::PS1 + 8 * i.d)); E(Df(52, i.d, b, d + 4)); E(lfd(i.d, ctx::SPILL)); } }
            if (up) { E(Df(14, i.a, i.a, d)); s.known &= ~(1u << i.a); }
            note("pair loaded or stored"); break; }
        case 59:
            if ((i.x & 31) == 24) { estimate(false, i.d, i.b, false); note("estimate"); if (i.rc) bad("float compare bits"); }
            else if (auto r = rounds.find(k); r != rounds.end()) { u32 t = 0; const bool free = emit && room(1); if (free) t = take(); else while (t == i.a || t == i.b || t == i.c || t == i.d) t++;
                if (!free) E(stfd(t, ctx::SPILL)); E(lfd(t, ctx::EST + 40)); E(w & ~(31u << 6) | t << 6); if (!free) E(lfd(t, ctx::SPILL)); note("factor rounded with the estimate"); }
            else if (factors.count(k)) { u32 t = 0; while (t == i.a || t == i.b || t == i.c || t == i.d) t++; E(stfd(t, ctx::SPILL)); E(stfd(i.c, ctx::EST)); for (u32 x : ESTIMATE_FACTOR_CODE) E(x); E(lfd(t, ctx::EST)); E(w & ~(31u << 6) | t << 6); E(lfd(t, ctx::SPILL)); note("factor rounded"); }
            else E(w);
            single(i.d); break;
        case 63:
            if ((i.x & 31) == 26) { estimate(true, i.d, i.b, false, twice.count(k)); note("estimate"); }
            else E(w);
            if (i.x == 12) single(i.d);
            break;
        case 4: {
            if (i.x == 1014) { trap("dcbz_l"); break; }
            if (save[k]) { if ((i.x & 63) == 6) { if (emit) forget(i.d); E(Xf(31, 2, 1, i.b, 21)); E(st(2, ctx::PS1 + 8 * i.d)); } else { if (emit) putback(i.d); E(ld(2, ctx::PS1 + 8 * i.d)); E(Xf(31, 2, 1, i.b, 149)); } note("whole float kept"); break; }
            unsigned x6 = i.x & 63; if (x6 == 6 && !(w >> 7 & 7) && i.a != 2 && i.b != 2 && !(i.a && close(i.a)) && !close(i.b) && (!emit || room(3))) {  // two floats at the sum of two registers
                if (i.a) { E(Xf(31, 2, i.a, i.b, 266)); E(clr(2, 2)); } else E(clr(2, i.b)); const bool one = w >> 10 & 1;
                if (emit) { forget(i.d); leave(i.d); if (wants) { int t = take(); E(one ? Df(48, t, 13, ctx::ONE) : Df(48, t, 2, 4)); E(Df(48, i.d, 2, 0)); becomes(i.d, t); } else E(Df(48, i.d, 2, 0)); }
                note("packed load made"); break;
            }
            if (x6 == 7 && !(w >> 7 & 7) && i.a != 2 && i.b != 2 && !(i.a && close(i.a)) && !close(i.b) && (!emit || room(1))) {  // and stored there
                const bool one = w >> 10 & 1; const int q = emit && !one ? H(i.d) : 0;
                if (i.a) { E(Xf(31, 2, i.a, i.b, 266)); E(clr(2, 2)); } else E(clr(2, i.b));
                E(Df(52, i.d, 2, 0)); if (!one) E(Df(52, q, 2, 4));
                note("packed store made"); break;
            }
            if (x6 == 6 || x6 == 7 || x6 == 38 || x6 == 39) { trap("packed load or store, indexed"); break; }
            if (factors.count(k)) bad("a pair with a factor to be rounded");
            note("pair calculated"); if (i.rc) bad("float compare bits");
            // how many floats of ours that takes: the second halves it reads, the one it makes, and one more where that has to be moved
            auto places = [&] { const int A = i.a, B = i.b, C = i.c, y = i.x & 31; std::set<int> h; int more = wants;
                if (y == 18 || y == 20 || y == 21) { if (wants) h = {A, B}; } else if (y == 25) { if (wants) h = {A, C}; } else if (y >= 28 || y == 23) { if (wants) h = {A, B, C}; }
                else if (y == 24 || y == 26) { if (wants) h = {B}; } else if (y == 10) { h = {B}; if (wants) h.insert(C); } else if (y == 11) { if (wants) h = {B}; }
                else if (y == 12) { if (wants) h = {A}; } else if (y == 13) { h = {C}; if (wants) h.insert(A); } else if (y == 14) { if (wants) h = {A, B}; } else if (y == 15) { h = {C}; if (wants) h.insert(A), h.insert(B); }
                else if (i.x == 0 || i.x == 32) more = 0; else if (i.x == 64 || i.x == 96) { h = {A, B}; more = 0; } else return 5;
                return int(h.size()) + more; };
            if (room(places()) && (fw || i.x == 64 || i.x == 96 || i.x == 0 || i.x == 32)) {
                const int A = i.a, B = i.b, C = i.c, X = i.d, x5 = i.x & 31; int p = -1; const bool two = wants; if (two) note("pair in floats");
                // the second half first, then the first one, which may write over what the second needs
                auto done = [&](u32 first, bool copy = false) {
                    if (two && p == X) { p = take(); E(fmr(p, X)); }
                    leave(X, X); if (!(copy && (first >> 11 & 31) == u32(X))) E(first); if (two) becomes(X, p); else forget(X);
                };
                auto ar = [&](int op, int a, int b, int c, int x) { p = take(); E(Af(op, p, a, b, c, x)); };
                bool did = true;
                if (x5 == 18 || x5 == 20 || x5 == 21) { if (two) { int a = H(A), b = H(B); ar(59, a, b, 0, x5); } done(Af(59, X, A, B, 0, x5)); }
                else if (x5 == 25) { if (two) { int a = H(A), c = H(C); ar(59, a, 0, c, 25); } done(Af(59, X, A, 0, C, 25)); }
                else if (x5 >= 28 || x5 == 23) { int o = x5 == 23 ? 63 : 59; if (two) { int a = H(A), b = H(B), c = H(C); ar(o, a, b, c, x5); } done(Af(o, X, A, B, C, x5)); }
                else if (x5 == 24 || x5 == 26) { note("estimate"); if (two) { int b = H(B); p = take(); estimate(x5 == 26, p, b, x5 == 26); } leave(X, X); estimate(x5 == 26, X, B, x5 == 26); if (two) becomes(X, p); else forget(X); }
                else if (x5 == 10) { int b = H(B); if (two) p = H(C); if (two && p == X && b == X) { p = take(); E(fmr(p, X)); } done(Af(59, X, A, b, 0, 21)); }
                else if (x5 == 11) { if (two) { int b = H(B); ar(59, A, b, 0, 21); } done(fmr(X, C), true); }
                else if (x5 == 12 || x5 == 13) { int c = x5 == 13 ? H(C) : C; if (two) { int a = H(A); ar(59, a, 0, c, 25); } done(Af(59, X, A, 0, c, 25)); }
                else if (x5 == 14 || x5 == 15) { int c = x5 == 15 ? H(C) : C; if (two) { int a = H(A), b = H(B); ar(59, a, b, c, 29); } done(Af(59, X, A, B, c, 29)); }
                else if (i.x == 0 || i.x == 32) E(Xf(63, X & 28, A, B, i.x));
                else if (i.x == 64 || i.x == 96) { int a = H(A), b = H(B); E(Xf(63, X & 28, a, b, i.x == 96 ? 32 : 0)); }
                else if (i.x == 40 || i.x == 136 || i.x == 264) { if (two) { int b = H(B); p = take(); E(Xf(63, p, 0, b, i.x)); } done(Xf(63, X, 0, B, i.x)); }
                else if (i.x == 72) { if (two) p = H(B); done(fmr(X, B), true); }
                else if (i.x == 528) { p = B; done(fmr(X, A), true); }
                else if (i.x == 560) { if (two) p = H(B); done(fmr(X, A), true); }
                else if (i.x == 592) { int a = H(A); p = B; done(fmr(X, a), true); }
                else if (i.x == 624) { int a = H(A); if (two) p = H(B); done(fmr(X, a), true); }
                else did = false;
                if (did) break;
            }
            note("pair calculated in memory"); if (emit && getenv("LIFT_ROOM")) printf("inmem %08X %d of %d\n", pc, __builtin_popcount(~guest), places()); if (emit) { for (int r : {int(i.a), int(i.b), int(i.c), int(i.d)}) { putback(r); half[r] = -1; } if (fw) leave(i.d); }
            // temporaries that the instruction does not use
            int t[3], n = 0; auto named = [&](int r) { return r == int(i.a) || r == int(i.b) || r == int(i.c) || r == int(i.d); };
            for (int r = 0; n < 3; r++) if (!named(r)) t[n++] = r;
            const int A = i.a, B = i.b, C = i.c, X = i.d, P = ctx::PS1;
            auto in = [&](int m) { for (int q = 0; q < m; q++) E(stfd(t[q], ctx::SPILL + 8 * q)); };
            auto un = [&](int m) { for (int q = 0; q < m; q++) E(lfd(t[q], ctx::SPILL + 8 * q)); };
            auto p1 = [&](int r) { return P + 8 * r; };
            unsigned x5 = i.x & 31;
            if (x5 == 18 || x5 == 20 || x5 == 21) { in(2); E(lfd(t[0], p1(A))); E(lfd(t[1], p1(B))); E(Af(59, t[0], t[0], t[1], 0, x5)); E(Af(59, X, A, B, 0, x5)); E(stfd(t[0], p1(X))); un(2); }
            else if (x5 == 25) { in(2); E(lfd(t[0], p1(A))); E(lfd(t[1], p1(C))); E(Af(59, t[0], t[0], 0, t[1], 25)); E(Af(59, X, A, 0, C, 25)); E(stfd(t[0], p1(X))); un(2); }
            else if (x5 >= 28 || x5 == 23) { int o = x5 == 23 ? 63 : 59; in(3); E(lfd(t[0], p1(A))); E(lfd(t[1], p1(B))); E(lfd(t[2], p1(C))); E(Af(o, t[0], t[0], t[1], t[2], x5)); E(Af(o, X, A, B, C, x5)); E(stfd(t[0], p1(X))); un(3); }
            else if (x5 == 24 || x5 == 26) { note("estimate"); in(1); E(lfd(t[0], p1(B))); estimate(x5 == 26, t[0], t[0], x5 == 26); estimate(x5 == 26, X, B, x5 == 26); E(stfd(t[0], p1(X))); un(1); }
            else if (x5 == 10) { in(2); E(lfd(t[0], p1(B))); E(lfd(t[1], p1(C))); E(Af(59, X, A, t[0], 0, 21)); E(stfd(t[1], p1(X))); un(2); }      // sum0: A0+B1, C1
            else if (x5 == 11) { in(2); E(lfd(t[0], p1(B))); E(Af(59, t[0], A, t[0], 0, 21)); E(fmr(X, C)); E(stfd(t[0], p1(X))); un(2); }              // sum1: C0, A0+B1
            else if (x5 == 12 || x5 == 13) { in(2); if (x5 == 13) E(lfd(t[1], p1(C))); else E(fmr(t[1], C)); E(lfd(t[0], p1(A))); E(Af(59, t[0], t[0], 0, t[1], 25)); E(Af(59, X, A, 0, t[1], 25)); E(stfd(t[0], p1(X))); un(2); }
            else if (x5 == 14 || x5 == 15) { in(3); if (x5 == 15) E(lfd(t[2], p1(C))); else E(fmr(t[2], C)); E(lfd(t[0], p1(A))); E(lfd(t[1], p1(B))); E(Af(59, t[0], t[0], t[1], t[2], 29)); E(Af(59, X, A, B, t[2], 29)); E(stfd(t[0], p1(X))); un(3); }
            else if (i.x == 0 || i.x == 32) E(Xf(63, X & 28, A, B, i.x));
            else if (i.x == 64 || i.x == 96) { in(2); E(lfd(t[0], p1(A))); E(lfd(t[1], p1(B))); E(Xf(63, X & 28, t[0], t[1], i.x == 96 ? 32 : 0)); un(2); }
            else if (i.x == 40 || i.x == 72 || i.x == 136 || i.x == 264) { in(1); E(lfd(t[0], p1(B))); if (i.x != 72) E(Xf(63, t[0], 0, t[0], i.x)); E(Xf(63, X, 0, B, i.x)); E(stfd(t[0], p1(X))); un(1); }
            else if (i.x == 528) { in(1); E(fmr(t[0], B)); E(fmr(X, A)); E(stfd(t[0], p1(X))); un(1); }                                              // A0 B0
            else if (i.x == 560) { in(1); E(lfd(t[0], p1(B))); E(fmr(X, A)); E(stfd(t[0], p1(X))); un(1); }                                          // A0 B1
            else if (i.x == 592) { in(2); E(fmr(t[0], B)); E(lfd(t[1], p1(A))); E(fmr(X, t[1])); E(stfd(t[0], p1(X))); un(2); }                    // A1 B0
            else if (i.x == 624) { in(2); E(lfd(t[0], p1(B))); E(lfd(t[1], p1(A))); E(fmr(X, t[1])); E(stfd(t[0], p1(X))); un(2); }                // A1 B1
            else trap("unknown pair instruction");
            break; }
        case 31: {
            // loads and stores with two registers -> the plain form through r2
            int plain = -1; bool ldx = false, up = false;
            switch (i.x) { case 23: plain = 32; ldx = true; break; case 55: plain = 32; ldx = up = true; break; case 87: plain = 34; ldx = true; break; case 119: plain = 34; ldx = up = true; break;
                case 279: plain = 40; ldx = true; break; case 311: plain = 40; ldx = up = true; break; case 343: plain = 42; ldx = true; break; case 375: plain = 42; ldx = up = true; break;
                case 151: plain = 36; break; case 183: plain = 36; up = true; break; case 215: plain = 38; break; case 247: plain = 38; up = true; break; case 407: plain = 44; break; case 439: plain = 44; up = true; break;
                case 535: plain = 48; ldx = true; break; case 567: plain = 48; ldx = up = true; break; case 599: plain = 50; ldx = true; break; case 631: plain = 50; ldx = up = true; break;
                case 663: plain = 52; break; case 695: plain = 52; up = true; break; case 727: plain = 54; break; case 759: plain = 54; up = true; break; }
            auto sum = [&] { if (i.a == 2 || i.b == 2) { uses2(2); if (i.a == i.b) bad("r2 twice"); } if (!i.a) E(clr(2, i.b)); else { E(Xf(31, 2, i.a, i.b, 266)); E(clr(2, 2)); } note("address of two registers"); };
            if (plain >= 0 && ((i.a && close(i.a)) || close(i.b) || (asks.to && game::unsure(pc)))) { if (emit) hardware.insert(pc); trap("hardware register"); if (up) set(i.a, true, true); if (ldx && plain < 48) set(i.d, true, true); else if (ldx && plain == 48) single(i.d); break; }
            if (plain >= 0 && plain < 48 && ldx && !up && i.a && i.d != 0 && i.d != 2 && i.d != 13 && i.a != 2 && i.b != 2) {   // the register to be loaded holds the address: r2 may have the place in the fifo
                E(Xf(31, i.d, i.a, i.b, 266)); E(clr(i.d, i.d)); note("address of two registers"); E(Df(plain == 42 ? 40 : plain, i.d, i.d, 0)); if (plain == 42) E(Xf(31, i.d, i.d, 0, 922)); set(i.d, true, plain < 42); break; }
            if (plain >= 0) { sum(); if (plain < 48 && i.d == 2) bad("r2 stored"); E(Df(plain == 42 ? 40 : plain, i.d, 2, 0)); if (plain == 42) E(Xf(31, i.d, i.d, 0, 922)); if (up) { E(mr(i.a, 2)); set(i.a, true, true); } if (ldx && plain < 48) set(i.d, true, plain < 42); if (ldx && plain == 48) single(i.d); break; }
            switch (i.x) {
            case 534: case 790: sum(); E(Xf(31, i.d, 0, 2, i.x)); set(i.d, true); break;
            case 662: case 918: case 983: sum(); E(Xf(31, i.d, 0, 2, i.x)); break;
            case 20: sum(); E(Xf(31, i.d, 0, 2, 20)); set(i.d, true); break;
            case 150: sum(); E(w & 0xFFE007FFu & ~0x1F0000u & ~0xF800u | 2u << 11); break;
            case 54: case 86: case 278: case 246: case 470: case 982: note("cache instruction dropped"); break;
            case 597: case 725: { const int n = i.b ? i.b : 32; if (n & 3 || !i.a) { trap("a row of bytes"); break; } need(i.a);  // a row of words by the number of bytes
                for (int q = 0; q < n / 4; q++) { const unsigned r = (i.d + q) & 31; E(Df(i.x == 597 ? 32 : 36, r, i.a, 4 * q)); if (i.x == 597) set(r, true, true); } break; }
            case 533: case 661: trap("a row of bytes"); if (i.x == 533) for (int r = 0; r < 32; r++) if (r != 1 && r != 2 && r != 13) set(r, true, true); break;
            case 1014: trap("dcbz"); break;
            case 598: case 854: E(w); break;
            case 0: case 32: if (w >> 21 & 1) bad("64-bit compare"); if (i.a == 2 || i.b == 2) uses2(2); E(w); break;
            case 4: E(w); break;
            case 19: E(w); set(i.d, true); break;
            case 144: E(w); break;
            case 83: E(Df(32, i.d, 13, ctx::MSR)); set(i.d, true); break;
            case 146: E(Df(36, i.d, 13, ctx::MSR)); break;
            case 371: E(w); if (((w >> 16 & 31) | (w >> 6 & 0x3E0)) == 269) { E(Df(32, 2, 13, ctx::DATE)); E(Xf(31, i.d, i.d, 2, 266)); } set(i.d, true); note("clock"); break;
            case 339: { int n = (w >> 16 & 31) | (w >> 6 & 0x3E0); if (who) { hwtrap(1); set(i.d, true, true); break; } if (auto t = tables.find(pc); n == 8 && came.count(pc)) { const u32 v = came[pc]; E(Df(15, i.d, 0, int16_t(v >> 16))); E(0x60000000u | i.d << 21 | i.d << 16 | (v & 0xFFFF)); setv(i.d, v, false); break; } else if (n == 8 && t != tables.end()) { E(Df(15, i.d, 0, int(t->second >> 16))); E(0x60000000u | i.d << 21 | i.d << 16 | (t->second & 0xFFFF)); set(i.d, false, true); note("table behind a call"); break; } if (n == 1 || n == 8 || n == 9) { E(w); set(i.d, true, true); } else { E(Df(32, i.d, 13, sprslot(n))); set(i.d, true, true); note("special register"); } break; }
            case 467: { int n = (w >> 16 & 31) | (w >> 6 & 0x3E0); if (n == 8 && backs.count(pc)) { int none = 0; const int b = base(i.d, none); E(Df(15, 2, b, game::WHERE >> 16)); E(Df(32, 2, 2, none)); E(mts(2, 8)); r2fifo = false; note("way back looked up"); break; } if (n == 1) E(w); else if (n == 22) trap("the timer"); else if (n == 9 && k + 1 < N && !ins[k + 1].leader && ins[k + 1].at == pc + 4 && (ins[k + 1].w == 0x4E800421u || ins[k + 1].w == 0x4E800420u)) {
                    // right before a jump to there: looked up at once
                    int f = i.d; if (!sure(f) || !f) { E(clr(2, f)); f = 2; } E(Df(15, 2, f, game::WHERE >> 16)); E(Df(32, 2, 2, 0)); E(mts(2, 9)); note("jump looked up");
                    if (const u32 to = usual(pc + 4)) { const u32 lo = to & 0xFFFF; E(Df(15, 2, i.d, int(int16_t(0x10000 - (to >> 16))))); E(10u << 26 | 28u << 21 | 2u << 16 | lo); } }
                else if (n == 8 || n == 9) { if (!sure(i.d)) { E(clr(2, i.d)); E(mts(2, n)); } else E(w); } else { if (n >= 912 && n < 920) { const int g = n - 912; if (s.known >> i.d & 1) { s.gknown |= 1u << g; s.gval[g] = s.val[i.d]; note("format known"); if (packed_fixed[g] != ~0u && packed_fixed[g] != s.val[i.d]) bad("a fixed format changes"); } else {
                    // the kind is written down (ori rX,scale<<8,kind; the same in the upper half), the scale comes from the model: looked up now, for all that follows
                    int kind = -1, src = i.d; for (int j = k - 1; j > 0 && j > k - 24; j--) { D p(ins[j].w); if (p.op == 31 && p.x == 444 && int(p.a) == src && int(p.d) != src) break; if (p.op == 24 && int(p.a) == src) { if ((ins[j].w & 0xFFFF) < 8) kind = ins[j].w & 7; break; } if ((p.op == 14 || p.op == 15 || p.op == 32) && int(p.d) == src) break; }
                    if (kind >= 4) { s.gknown |= 1u << g; s.gval[g] = 0x3F003F00u | kind | kind << 16; note("format with a scale of the model's"); }
                    else { s.gknown &= ~(1u << g); bad("format not known"); }
                    if (kind >= 4) for (int up = 0; up < 2; up++) { E(Df(21, i.d, 2, 0) | 26u << 11 | 26u << 6 | 29u << 1); E(Xf(31, 2, 2, 13, 266)); E(Df(32, 2, 2, up ? ctx::UPSCALE : ctx::SCALE)); E(Df(36, 2, 13, ctx::DYN + 8 * g + 4 * up)); }
                } } if (i.d == 2) uses2(2); E(Df(36, i.d, 13, sprslot(n))); note("special register"); } break; }
            case 595: case 659: case 210: case 242: case 310: case 438: trap("privileged"); break;
            default: {
                unsigned x9 = i.x & 511; bool oe = i.x >> 9;
                switch (x9) {
                case 10: case 138: case 8: case 136: {  // addc adde subfc subfe
                    if (oe) bad("overflow bit"); int a = 2, b = i.b; E(extsw(2, i.a)); if (i.b == i.a) b = 2; else { E(extsw(i.b, i.b)); s.clean &= ~(1u << i.b); s.strict &= ~(1u << i.b); if (i.b == 1) bad("stack pointer in a carry"); }
                    E(Xf(31, i.d, a, b, i.x)); set(i.d, false); lt(i.d, 0, i.rc); note("carry"); break; }
                case 202: case 234: case 200: case 232: if (oe) bad("overflow bit"); E(extsw(2, i.a)); E(Xf(31, i.d, 2, 0, i.x)); set(i.d, false); lt(i.d, 0, i.rc); note("carry"); break;
                case 266: case 40: case 235: case 75: case 11: case 491: case 459: case 104: {
                    if (oe) bad("overflow bit"); if (i.a == 2 || (i.b == 2 && x9 != 104)) { uses2(2); note("r2 in a calculation"); }
                    E(w & ~1u); set(i.d, false); lt(i.d, 0, i.rc); break; }
                default: {
                    bool S = isclean(i.d), B = isclean(i.b), c = false;
                    if (i.d == 2 && (i.x != 444 || i.b == 2)) uses2(2);
                    switch (i.x) {
                    case 28: c = S || B; break; case 60: c = S; break; case 444: c = S && B; break; case 316: c = S && B; break; case 412: case 476: case 284: case 124: c = false; break;
                    case 24: case 536: c = true; break; case 792: case 824: c = false; break; case 26: c = true; break; case 954: case 922: c = true; break;
                    default: trap("unknown instruction"); return;
                    }
                    if (i.a == 2 || i.a == 13) { note("base register kept"); break; }
                    bool sr = i.x == 444 ? sure(i.d) && sure(i.b) : i.x == 28 ? sure(i.d) || sure(i.b) : i.x == 24 || i.x == 536 || i.x == 26;
                    bool kn = i.x == 444 && s.known >> i.d & 1 && s.known >> i.b & 1; u32 v = s.val[i.d] | s.val[i.b];
                    E(w & ~1u); set(i.a, c, sr); lt(i.a, 0, i.rc);
                    if (kn) { s.known |= 1u << i.a; s.val[i.a] = v; }
                    break; }
                }
            } }
            break; }
        default:
            if (w) trap("unknown instruction"); else E(0x7FE00008);  // padding: stop
        }
        s.known &= ~(1u << 2 | 1u << 13); s.clean |= 1u << 1 | 1u << 13; s.strict |= 1u << 13; s.strict &= s.clean;
    };

    // ---- what is known at each block's start
    vector<State> st0(N); vector<char> seen(N, 0); vector<int> work;
    State none; memset(&none, 0, sizeof none); none.clean = 1u << 1 | 1u << 13; none.strict = 1u << 13;
    for (int k = 0; k < N; k++) if (entry[k]) { st0[k] = none; seen[k] = 1; work.push_back(k); }
    auto merge = [&](int k, const State& s) {
        if (entry[k]) return;
        if (!seen[k]) { st0[k] = s; seen[k] = 1; work.push_back(k); return; }
        State m = st0[k]; m.near |= s.near; m.clean &= s.clean; m.strict &= s.strict; u32 kn = m.known & s.known; for (int r = 0; r < 32; r++) if (kn >> r & 1 && m.val[r] != s.val[r]) kn &= ~(1u << r); m.known = kn; u32 gk = m.gknown & s.gknown; for (int g = 0; g < 8; g++) if (gk >> g & 1 && m.gval[g] != s.gval[g]) gk &= ~(1u << g); m.gknown = gk;
        if (!same(m, st0[k])) { st0[k] = m; work.push_back(k); }
    };
    for (;;) {  // again when a variable turned out to hold the address of a hardware register
    while (!work.empty()) {
        int k = work.back(); work.pop_back(); State s = st0[k];
        for (;;) {
            D i(ins[k].w); u32 w = ins[k].w; step(s, k);
            bool call = (i.op == 16 || i.op == 18 || (i.op == 19 && (i.x == 16 || i.x == 528))) && w & 1;
            bool stop = (i.op == 18 && !(w & 1)) || (i.op == 19 && (i.x == 16 || i.x == 528 || i.x == 50) && !(w & 1) && (i.d & 20) == 20);
            if (call) { s.clean &= KEEP; s.strict &= KEEP; s.known &= KEEP; s.near &= KEEP; if (target[k] >= 0) s.gknown &= ~sets[target[k]]; } else if (target[k] >= 0) merge(target[k], s);
            if (stop || k + 1 >= N || ins[k + 1].at != ins[k].at + 4) break;
            k++; if (ins[k].leader) { merge(k, s); break; }
        }
    }
        if (!grew) break;
        grew = false; seen.assign(N, 0);
        for (int k = 0; k < N; k++) if (entry[k]) { st0[k] = none; seen[k] = 1; work.push_back(k); }
    }
    if (const char* e = getenv("LIFT_SHOW")) { const int k = at(strtoul(e, 0, 16)); for (int q = k; q < k + 14; q++) fprintf(stderr, "%08x %08x live %08x\n", ins[q].at, ins[q].w, glive[q]); }
    // ---- what a function puts on its stack and soon reads back (its return address, the registers it has to keep): a PS3
    // waits 40 steps for that. Where a register stays free from there to there, in this function and in all it calls, a copy
    // waits in it. The words on the stack are written all the same.
    keptIn.assign(N, 0); keptFrom.assign(N, 0); copied.assign(N, 0);
    if (!getenv("LIFT_ASIS") && !counting) {
        const u32 ALL_ = 0x1FF9u, MAY = 0x1FF8u;  // r0, r3 to r12; and those a copy can wait in
        vector<char> begins_(N, 0); for (int k = 0; k < N; k++) if (target[k] >= 0 && ins[k].w & 1) begins_[target[k]] = 1;
        vector<char> toChip(N, 0); { State s = none; for (int k = 0; k < N; k++) { if (ins[k].leader) s = seen[k] ? st0[k] : none; D q(ins[k].w);
            if (q.a && s.known >> q.a & 1 && ((q.op >= 52 && q.op <= 55) || q.op == 60 || q.op == 61)) toChip[k] = (s.val[q.a] + (q.op >= 60 ? int(ins[k].w << 20) >> 20 : q.imm) & 0xFFFFFF00u) == 0xCC008000u;
            step(s, k); if ((q.op == 16 || q.op == 18 || (q.op == 19 && (q.x == 16 || q.x == 528))) && ins[k].w & 1) { s.clean &= KEEP; s.strict &= KEEP; s.known &= KEEP; s.near &= KEEP; } } }
        std::multimap<int, int> into; for (int k = 0; k < N; k++) if (target[k] >= 0 && !(ins[k].w & 1)) into.insert({target[k], k});
        std::map<int, u32> done; std::set<int> open; size_t copies = 0;
        struct Way { bool call, leaves, always, pointer; };
        auto way = [&](int k) { D i(ins[k].w); const bool l = ins[k].w & 1, rg = i.op == 19 && (i.x == 16 || i.x == 528), j = i.op == 18 || i.op == 16 || rg; return Way{j && l, rg && !l, j && !l && (i.op == 18 || (i.d & 20) == 20), rg && i.x == 528}; };
        std::function<u32(int)> loses;  // the registers that may be others when the function comes back
        auto here = [&](int k) -> u32 { const u32 w = ins[k].w, g = g_moves(w, true); D i(w); if (i.op == 46 || i.op == 47 || (i.op == 19 && i.x == 50) || (g_moves(w, false) == ~0u) || toChip[k]) return ALL_; return (g | lose[k]) & ALL_; };
        loses = [&](int f) -> u32 {
            auto d = done.find(f); if (d != done.end()) return d->second; if (!open.insert(f).second) return ALL_;
            const u32 pc = ins[f].at; u32 all = 0;
            if (hle.count(pc) || fast.count(pc)) all = ALL_;
            else {
                vector<int> body; std::set<int> been; vector<int> todo{f};
                while (!todo.empty()) { int k = todo.back(); todo.pop_back();
                    for (; ; k++) { if (k < 0 || k >= N) { all = ALL_; break; } if (k != f && (begins_[k] || hle.count(ins[k].at))) { all |= loses(k); break; } if (!been.insert(k).second) break; body.push_back(k); if (body.size() > 6000) { all = ALL_; break; }
                        if (waits.count(ins[k].at) || soft.count(ins[k].at)) all |= 0x19u; if (hooks.count(ins[k].at) || big.count(ins[k].at) || loops.count(ins[k].at)) all |= ALL_;
                        all |= here(k); const Way y = way(k);
                        if (y.call) all |= target[k] >= 0 && !y.pointer ? loses(target[k]) : ALL_;
                        else if (y.leaves) { if (y.pointer) all = ALL_; if (y.always) break; }
                        else if (target[k] >= 0) todo.push_back(target[k]); else if (D(ins[k].w).op == 18 || D(ins[k].w).op == 16) all = ALL_;
                        if (y.always) break; if (k + 1 >= N || ins[k + 1].at != ins[k].at + 4) { all = ALL_; break; } } }
                // its copies: from the store, in the row of instructions the function begins with, to the loads
                for (int S = f; S < f + 40 && S < N && !(S > f && ins[S].leader) && !way(S).call && !way(S).leaves; S++) {
                    D q(ins[S].w); if (q.op != 36 || q.a != 1 || keptIn[S] || q.d == 1 || q.d == 2 || q.d == 13 || (q.d >= 3 && q.d <= 12)) continue;
                    // only what the caller's registers held, or the return address: no variable of the function's own
                    int from = -1; for (int k = S - 1; k >= f; k--) if (g_moves(ins[k].w, true) >> q.d & 1) { from = k; break; }
                    if (q.d ? from >= 0 : from < 0 || ins[from].w != 0x7C0802A6u) continue;
                    std::set<int> reach; vector<int> next{S + 1}, loads; u32 no = glive[S] | copied[S]; bool good = true; size_t least = 1000;
                    while (good && !next.empty()) { int k = next.back(); next.pop_back();
                        for (; good; k++) {
                            if (k >= N || k <= S || ins[k].at - ins[S].at > 4096 || (k != f && (begins_[k] || hle.count(ins[k].at)))) { good = false; break; } if (!reach.insert(k).second) break;
                            D i(ins[k].w); const u32 w = ins[k].w; const bool moves1 = g_moves(w, true) >> 1 & 1;
                            if (moves1) { if (i.op == 14 && i.a == 1) { no |= glive[k]; break; } good = false; break; }
                            const bool puts = (i.op >= 36 && i.op <= 39) || i.op == 44 || i.op == 45 || i.op == 47 || (i.op >= 52 && i.op <= 55) || i.op == 60 || i.op == 61;
                            if (puts && i.a == 1) { const int o = i.op >= 60 ? int(w << 20) >> 20 : i.imm; if (o < q.imm + 4 && o + 8 > q.imm && !(i.op < 40 && (i.op & ~1) == 36 && o != q.imm) && !(i.op == 52 && o != q.imm)) { good = false; break; } }
                            no |= glive[k] | copied[k] | here(k) | (g_moves(w, false) == ~0u ? ~0u : g_moves(w, false));
                            if (i.op == 32 && i.a == 1 && i.imm == q.imm && i.d != q.d) { good = false; break; }
                            if (i.op == 32 && i.a == 1 && i.imm == q.imm) { loads.push_back(k); least = std::min(least, size_t(reach.size())); }
                            const Way y = way(k); if (y.pointer && !y.call) { good = false; break; }
                            if (y.call) no |= target[k] >= 0 && !y.pointer ? loses(target[k]) : ALL_;
                            else if (y.leaves) { if (y.always) break; }
                            else if (target[k] >= 0) next.push_back(target[k]); else if (i.op == 18 || i.op == 16) good = false;
                            if (y.always) break; if (k + 1 >= N || ins[k + 1].at != ins[k].at + 4) good = false; } }
                    if (!good || loads.empty() || !(MAY & ~no)) continue;
                    for (int k : reach) { if (k != S + 1 && !reach.count(k - 1) && ins[k - 1].at + 4 == ins[k].at && !way(k - 1).always) good = false; if (entry[k] && !(k > 0 && way(k - 1).call)) good = false; for (auto e = into.lower_bound(k); e != into.end() && e->first == k; ++e) if (!reach.count(e->second)) good = false; }
                    if (!good) continue;
                    const int X = 31 - __builtin_clz(MAY & ~no); keptIn[S] = X; for (int k : loads) keptFrom[k] = X; for (int k : reach) copied[k] |= 1u << X; copied[S] |= 1u << X; all |= 1u << X; copies++;
                }
            }
            open.erase(f); return done[f] = all;
        };
        for (int k = 0; k < N; k++) if (begins_[k] || (entry[k] && D(ins[k].w).op == 37)) loses(k);
        count["kept in a register beside the stack"] = int(copies);
    }
    // ---- the code
    // LIFT_COUNT=1: the code counts how often it does what a PS3 is slow at (ps3/src/gx_front.cpp puts it in the log)
    auto touches = [](unsigned x) { for (unsigned y : {23u, 55u, 87u, 119u, 279u, 311u, 343u, 375u, 534u, 535u, 567u, 599u, 631u, 790u, 20u, 533u, 597u, 151u, 183u, 215u, 247u, 407u, 439u, 662u, 663u, 695u, 727u, 759u, 983u, 918u, 150u, 1014u}) if (x == y) return true; return false; };
    static const char* const kinds[] = {"", "graphics fifo", "graphics fifo floats", "pair calculated", "pair loaded or stored", "second half filled", "jump looked up", "whole float kept", "our function", "address cleared", "address of two registers", "carry", "estimate"};
    auto add = [&](int slot, int n) { const int o = ctx::BASE + 0x600 + 4 * slot; buf.push_back({Df(32, 2, 13, o), 0, 0}); buf.push_back({Df(14, 2, 2, n), 0, 0}); buf.push_back({Df(36, 2, 13, o), 0, 0}); };
    auto counted = [&](u32 a) { if (a < 0x81800000u) return true; const game::Module* in = nullptr; for (auto& m : modules) if (m.image <= a && (!in || m.image > in->image)) in = &m; return in && (!strncmp(in->name, "ft_", 3) || !strncmp(in->name, "st_", 3)); };
    emit = true; State s = none;
    for (int k = 0; k < N; k++) {
        if (ins[k].leader) { s = seen[k] ? st0[k] : none; for (auto& e : source) e.b = -1; }
        const bool toFifo = [&] { D q(ins[k].w); if (!q.a || !(s.known >> q.a & 1)) return false; const u32 e = s.val[q.a] + (q.op >= 56 ? int(ins[k].w << 20) >> 20 : q.imm); return (e & 0xFFFFFF00u) == 0xCC008000u; }(); loaded[0].b = loaded[1].b = -1;
        buf.clear(); const auto before = counting ? count : std::map<std::string, int>(); step(s, k); D i(ins[k].w);
        {   // what of the sources still holds
            const u32 w = ins[k].w, f = f_writes(w) | ps1_writes(w), g = g_moves(w, true); const bool writes = ((i.op >= 36 && i.op <= 39) || i.op == 44 || i.op == 45 || i.op == 47 || (i.op >= 52 && i.op <= 55) || i.op == 60 || i.op == 61) && !toFifo;
            const bool other = i.op == 31 ? g_moves(w, false) == ~0u || !g || (i.x == 183 || i.x == 247 || i.x == 439 || i.x == 695 || i.x == 759) : i.op == 4 ? (i.x & 63) == 7 || (i.x & 63) == 39 || i.x == 1014 : i.op == 16 || i.op == 17 || i.op == 18 || i.op == 19;
            for (int q = 0; q < 64; q++) if (source[q].b >= 0 && (writes || other || f >> (q & 31) & 1 || (source[q].b < 32 && g >> source[q].b & 1))) source[q].b = -1;
            for (int q = 0; q < 2; q++) if (loaded[q].b >= 0) source[i.d + 32 * q] = loaded[q];
        }
        // the place in the graphics fifo goes back to memory before r2 is needed for something else, and before any jump
        const bool ends = k + 1 >= N || ins[k + 1].leader || ins[k + 1].at != ins[k].at + 4;
        auto commit = [&](bool front) { vector<Op> c; if (fifo_at) c.push_back({Df(14, 2, 2, fifo_at), 0, 0}); c.push_back({Df(36, 2, 13, ctx::FIFO), 0, 0}); buf.insert(front ? buf.begin() : buf.end(), c.begin(), c.end()); r2fifo = false; };
        if (r2fifo && !fifo_now) { bool must = false; for (auto& o : buf) must |= o.kind || (o.w >> 26) == 19 || names_r2(o.w); if (must) commit(true); }
        if (r2fifo && (ends || counting || fifo_at > 30000)) commit(false);
        fifo_now = false;
        // second halves: those nobody needs any more are forgotten; before a jump's target the others go to memory
        { const u32 h = u32(fout[k] >> 32); for (int r = 0; r < 32; r++) if (half[r] >= 0) { if (!(h >> r & 1)) { half[r] = -1; dirty &= ~(1u << r); } else if (ends) { if (dirty >> r & 1) { buf.push_back({stfd(half[r], ctx::PS1 + 8 * r), 0, 0}); count["second half to memory"]++; } half[r] = -1; dirty &= ~(1u << r); } } }
        if (counting) {
            auto made = std::move(buf); buf.clear();
            const size_t line = ins[k].at < 0x81800000u ? (ins[k].at - 0x80004000u) >> 6 : 0x30000u + ((ins[k].at - 0x81800000u) >> 6);
            if (tracing && line < ran.size() && ran[line]) {
                const int keep = ctx::BASE + 0x640, next = ctx::BASE + 0x650; auto o = [&](u32 w) { buf.push_back({w, 0, 0}); };
                auto put = [&](u32 one, u32 two) { o(Df(62, 3, 13, keep)); o(one); if (two) o(two); o(Df(32, 2, 13, next)); o(Df(25, 2, 2, int(0x9380))); o(Df(36, 3, 2, 0)); o(Df(14, 2, 2, 4)); o(21u << 26 | 2u << 21 | 3u << 16 | 8u << 11 | 29u << 6 | 29u << 1); o(31u << 26 | 2u << 21 | 3u << 16 | 2u << 11 | 40u << 1); o(21u << 26 | 2u << 21 | 2u << 16 | 9u << 6 | 29u << 1); o(Df(36, 2, 13, next)); o(Df(58, 3, 13, keep)); };
                if (ins[k].leader) { const u32 a = ins[k].at & 0x7FFFFFFFu; put(Df(15, 3, 0, int(a >> 16)), Df(24, 3, 3, int(a & 0xFFFF))); }
                const bool pairs = i.op == 56 || i.op == 57 || i.op == 60 || i.op == 61, two = i.op == 31 && touches(i.x);
                if ((pairs || (i.op >= 32 && i.op < 56) || two) && i.a != 1 && i.a != 2 && i.a != 13 && (i.a || two)) {
                    const int d = pairs ? int(ins[k].w << 20) >> 20 : i.imm;
                    if (!two) put(Df(14, 3, i.a, d), 0); else if (i.a) put(31u << 26 | 3u << 21 | i.a << 16 | i.b << 11 | 266u << 1, 0); else put(31u << 26 | i.b << 21 | 3u << 16 | i.b << 11 | 444u << 1, 0);
                }
            }
            if (ins[k].leader && !tracing && (!lean || counted(ins[k].at))) {
                int n = 1; while (k + n < N && !ins[k + n].leader && n < 4000) n++;
                if (!lean || ins[k].at < 0x81800000u) add(0, n);
                // and where: one number for every 64 bytes of the game's code (ps3/src/runtime.cpp writes them to a file)
                {   // the program's own code first, the modules' from 512 KB on
                    const u32 a0 = ins[k].at, to = game::IMAGE_END + (a0 < 0x81800000u ? ((a0 - 0x80004000u) >> 6) * 4 : 0xC0000u + ((a0 - 0x81800000u) >> 6) * 4); const int lo = int16_t(to), hi = int((to - u32(lo)) >> 16), keep = ctx::BASE + 0x640;
                    buf.push_back({Df(62, 3, 13, keep), 0, 0}); buf.push_back({Df(14, 3, 0, 0), 0, 0}); buf.push_back({Df(25, 3, 3, hi), 0, 0});
                    buf.push_back({Df(32, 2, 3, lo), 0, 0}); buf.push_back({Df(14, 2, 2, n), 0, 0}); buf.push_back({Df(36, 2, 3, lo), 0, 0}); buf.push_back({Df(58, 3, 13, keep), 0, 0});
                }
            }
            for (int q = 1; !tracing && !lean && q < int(sizeof kinds / sizeof *kinds); q++) { auto a = count.find(kinds[q]); auto b = before.find(kinds[q]); int n = (a == count.end() ? 0 : a->second) - (b == before.end() ? 0 : b->second); if (n > 0) add(q, n); }
            // behind the jump into ours, which comes back to right behind itself (game_image.h: WAIT_SKIP)
            if (tracing) {      // what is asked for ahead of time is written down as well, with the two highest bits turned round
                std::vector<Op> with; auto o = [&](u32 w) { with.push_back({w, 0, 0}); }; const int keep = ctx::BASE + 0x640, next = ctx::BASE + 0x650, keep2 = ctx::BASE + 0x658;
                for (auto& m : made) { if (m.kind || m.w != (31u << 26 | 2u << 11 | 278u << 1)) { with.push_back(m); continue; }
                    o(Df(62, 2, 13, keep2)); o(Df(62, 3, 13, keep)); o(Df(27, 2, 3, int(0xC000))); o(Df(32, 2, 13, next)); o(Df(25, 2, 2, int(0x9380))); o(Df(36, 3, 2, 0)); o(Df(14, 2, 2, 4)); o(21u << 26 | 2u << 21 | 3u << 16 | 8u << 11 | 29u << 6 | 29u << 1); o(31u << 26 | 2u << 21 | 3u << 16 | 2u << 11 | 40u << 1); o(21u << 26 | 2u << 21 | 2u << 16 | 9u << 6 | 29u << 1); o(Df(36, 2, 13, next)); o(Df(58, 3, 13, keep)); o(Df(58, 2, 13, keep2)); }
                made = std::move(with);
            }
            const size_t jump = (waits.count(ins[k].at) || (hle.count(ins[k].at) && !fast.count(ins[k].at))) && made.size() >= 4 ? 4 : 0;
            buf.insert(buf.begin(), made.begin(), made.begin() + jump); buf.insert(buf.end(), made.begin() + jump, made.end());
        }
        if ((i.op == 16 || i.op == 18 || (i.op == 19 && (i.x == 16 || i.x == 528))) && ins[k].w & 1) { s.clean &= KEEP; s.strict &= KEEP; s.known &= KEEP; s.near &= KEEP; if (target[k] >= 0) s.gknown &= ~sets[target[k]]; }
        ins[k].first = u32(ops.size()); ins[k].n = uint16_t(buf.size()); ops.insert(ops.end(), buf.begin(), buf.end());
    }
    // ---- the place in the graphics fifo stays in r2 across the jumps inside a function: a load right behind the store of the
    // same is 40 cycles of waiting for a PS3. Behind a call, a trap or an entrance from elsewhere nothing is known of r2.
    if (!counting && !getenv("LIFT_FIFO_AS_IS")) {
        constexpr u32 LOAD = 32u << 26 | 2u << 21 | 13u << 16, STORE = 36u << 26 | 2u << 21 | 13u << 16; const u32 slot = u32(ctx::FIFO) & 0xFFFF;
        std::vector<std::vector<Op>> of(N); for (int k = 0; k < N; k++) of[k].assign(ops.begin() + ins[k].first, ops.begin() + ins[k].first + ins[k].n);
        // what an instruction does to "r2 holds what the memory holds": 1 it does from here on, 0 no longer, -1 as before
        auto does = [&](const Op& o) { const D q(o.w); const u32 h = o.w >> 26;
            if (!o.kind && (o.w == (LOAD | slot) || o.w == (STORE | slot))) return 1;
            if (o.kind) return o.kind >= 3 || o.w & 1 ? 0 : -1;
            if (h == 16 || h == 18 || h == 3 || h == 2 || h == 17 || (h == 31 && (q.x == 4 || q.x == 68))) return 0;
            if (h == 19) return (q.x == 16 || q.x == 528) && o.w & 1 ? 0 : -1;
            if (h == 59 || h == 63 || h == 4) return -1;
            if (h >= 48 && h < 56) return q.a == 2 && h & 1 ? 0 : -1;   // the odd ones move their address on
            if ((h == 36 || h == 38 || h == 44 || (h == 62 && !(o.w & 3))) && q.d != 13) return q.a == 13 && u32(o.w & 0xFFFF) == slot ? 0 : -1;
            return names_r2(o.w) ? 0 : -1; };
        auto falls = [&](int k) { const D q(ins[k].w); if (k + 1 >= N || ins[k + 1].at != ins[k].at + 4) return false; if (q.op == 18) return bool(ins[k].w & 1); if ((q.op == 19 && (q.x == 16 || q.x == 528)) || q.op == 16) return (ins[k].w >> 21 & 20) != 20 || ins[k].w & 1; return true; };
        auto jumps = [&](int k) { const u32 h = ins[k].w >> 26; return (h == 16 || h == 18) && !(ins[k].w & 1) ? target[k] : -1; };
        auto closed = [&](int k) { return entry[k] || begins(k) || (ins[k].leader && !seen[k]) || hle.count(ins[k].at) || soft.count(ins[k].at) || waits.count(ins[k].at); };
        std::multimap<int, int> into; for (int k = 0; k < N; k++) if (jumps(k) >= 0) into.insert({jumps(k), k});
        auto before = [&](int k) { std::vector<int> v; if (k && falls(k - 1)) v.push_back(k - 1); for (auto e = into.lower_bound(k); e != into.end() && e->first == k; ++e) v.push_back(e->second); return v; };
        std::vector<char> in, out; int gone = 0, ahead = 0;
        auto flow = [&] { in.assign(N, 1); out.assign(N, 1); for (bool more = true; more;) { more = false; for (int k = 0; k < N; k++) {
                char v = 1; if (closed(k)) v = 0; else if (!ins[k].leader) v = k && falls(k - 1) ? out[k - 1] : 0; else { const auto from = before(k); v = !from.empty(); for (int p : from) v &= out[p]; }
                in[k] = v; for (auto& o : of[k]) { const int d = does(o); if (d >= 0) v = char(d); } if (v != out[k]) { out[k] = v; more = true; } } } };
        flow();
        for (int turn = 0; turn < 3; turn++) { int put = 0;
            for (int k = 0; k < N; k++) if (ins[k].leader && !closed(k) && !in[k]) {
                bool wants = false; for (int j = k; j < N && (j == k || (!ins[j].leader && falls(j - 1))); j++) { bool stop = false; for (auto& o : of[j]) if (does(o) >= 0 || o.kind) { wants = !o.kind && o.w == (LOAD | slot); stop = true; break; } if (stop) break; }
                if (!wants) continue;
                const auto from = before(k); bool round = false, can = true; std::vector<int> lack;
                for (int p : from) if (out[p]) round |= p >= k; else { lack.push_back(p); if (jumps(p) == p || p >= k) can = false; for (auto& o : of[p]) can &= does(o) < 0; }
                if (!round || !can) continue;
                for (int p : lack) { size_t q = 0; while (q < of[p].size() && !of[p][q].kind && (of[p][q].w >> 26) != 19) q++; of[p].insert(of[p].begin() + q, Op{LOAD | slot, 0, 0}); put++; }
            }
            ahead += put; if (!put) break; flow(); }
        for (int k = 0; k < N; k++) { char v = in[k]; std::vector<Op> keep; for (auto& o : of[k]) { if (v && !o.kind && o.w == (LOAD | slot)) { gone++; continue; } keep.push_back(o); const int d = does(o); if (d >= 0) v = char(d); } of[k] = std::move(keep); }
        ops.clear(); for (int k = 0; k < N; k++) { ins[k].first = u32(ops.size()); ins[k].n = uint16_t(of[k].size()); ops.insert(ops.end(), of[k].begin(), of[k].end()); }
        count["fifo place still known"] = gone; count["fifo place loaded before a loop"] = ahead;
    }
    // ---- the order a PS3 likes (order.cpp), between two jumps. An instruction with a jump inside what became of it (into
    // ours, or a function written by hand) stays as it is.
    by.resize(ops.size()); for (int k = 0; k < N; k++) for (int q = 0; q < ins[k].n; q++) by[ins[k].first + q] = k;
    if (!counting && !getenv("LIFT_ASIS")) {
        std::vector<Op*> row; std::vector<size_t> spot; size_t moved = 0, rows = 0;
        auto end = [&] { std::vector<int> to; if (reorder(row, to)) { std::vector<Op> o; std::vector<int> b; for (int q : to) { o.push_back(*row[q]); b.push_back(by[spot[q]]); } for (size_t q = 0; q < row.size(); q++) { moved += size_t(to[q]) != q; ops[spot[q]] = o[q]; by[spot[q]] = b[q]; } rows++; } row.clear(); spot.clear(); };
        for (int k = 0; k < N; k++) {
            if (ins[k].leader || ins[k].at != ins[k - 1].at + 4) end();
            bool jumps = false; for (int q = 0; q < ins[k].n; q++) { const Op& o = ops[ins[k].first + q]; const u32 h = o.w >> 26; jumps |= o.kind || h == 16 || h == 18 || h == 19; }
            for (int q = 0; q < ins[k].n; q++) { Op& o = ops[ins[k].first + q]; if (jumps || Ppu::of(o.w).fixed) { end(); continue; } row.push_back(&o); spot.push_back(ins[k].first + q); if (row.size() == 160) end(); }
        }
        end(); count["rows in another order"] = int(rows); count["instructions in another place"] = int(moved);
    }
    whole.assign(N, 1); { int most = -1; for (int k = 0; k < N; k++) { for (int q = 0; q < ins[k].n; q++) most = std::max(most, by[ins[k].first + q]); whole[k] = most <= k; } }
    // ---- places. A piece begins where something jumps to, or where it can. The pieces that ran in recorded play stand in a row,
    // in the game's order, and the others behind all of them: a PS3 fetches 128 bytes at a time and keeps 32 KB, and half of
    // what the game's functions consist of hardly ever runs. First of all come those that run in every picture of a match: that
    // is what the 512 KB behind the 32 have to hold. Where a piece went on into one that is elsewhere now, a jump
    // follows it; a jump over such a piece is turned around, so that what usually happens needs none.
    struct Piece { int from, to, hot; int link; bool turned; }; vector<Piece> pieces;
    for (int k = 0; k < N; k++) { if (!k || ins[k].leader || ins[k].at != ins[k - 1].at + 4) pieces.push_back({k, k, always.count(ins[k].at) ? 2 : often.count(ins[k].at) ? 1 : 0, -1, false}); pieces.back().to = k + 1; }
    vector<int> row; for (int hot = 2; hot >= 0; hot--) for (int p = 0; p < int(pieces.size()); p++) if (pieces[p].hot == hot) row.push_back(p);
    for (size_t r = 0; r < row.size(); r++) {
        const int p = row[r]; Piece& P = pieces[p]; const Ins& last = ins[P.to - 1]; if (P.to >= N || ins[P.to].at != last.at + 4 || (r + 1 < row.size() && row[r + 1] == p + 1)) continue;
        Op* o = last.n ? &ops[last.first + last.n - 1] : nullptr; if (o && ((o->kind == 1 && !(o->w & 1)) || o->w == 0x4E800020 || o->w == 0x4E800420)) continue;
        const u32 BO = o ? o->w >> 21 & 31 : 0; const bool turns = (BO & 0x14) == 4 || (BO & 0x14) == 0x10;      // on a condition alone, or on the counter alone
        if (o && o->kind == 2 && !(o->w & 1) && turns && r + 1 < row.size() && at(o->to) == pieces[row[r + 1]].from) {
            o->w ^= (BO & 0x14) == 4 ? 8u << 21 : 2u << 21; const bool said = (BO & 0x14) == 4 ? BO & 2 : BO & 8; if (said) o->w ^= 1u << 21; o->to = ins[P.to].at; P.turned = true; count["jump turned around"]++;
        } else { P.link = P.to; count["jump to the piece that followed"]++; }
    }
    // a conditional branch reaches 32 KB. Among the pieces in the row those that do not get there jump to a jump, which stand
    // between them now and then; among the others the branch itself becomes two
    vector<char> far(ops.size(), 0); vector<u32> stubAt(ops.size(), 0); vector<vector<int>> pool(row.size());       // behind which piece of the row there are jumps, and to where
    // Any other jump reaches 32 MB. Those that do not get there go by way of a jump in the middle of the program
    std::map<int, u32> relay; size_t middle = 0; { u64 all = 0, h = 0; for (auto& r : row) for (int k = pieces[r].from; k < pieces[r].to; k++) all += ins[k].n;
        for (size_t r = 0; r < row.size(); r++) { const Piece& P = pieces[row[r]]; for (int k = P.from; k < P.to; k++) h += ins[k].n; const Ins& last = ins[P.to - 1]; const Op* o = last.n ? &ops[last.first + last.n - 1] : nullptr;
            if (h * 2 >= all && !P.hot && (P.link >= 0 || P.to >= N || (o && ((o->kind == 1 && !(o->w & 1)) || o->w == 0x4E800020 || o->w == 0x4E800420)))) { middle = r; break; } } }
    auto near = [&](u32 here, u32 to) { const int64_t d = int64_t(to) - int64_t(here); return d <= 0x1FFFFFC && d >= -0x2000000; };
    for (bool more = true; more;) {
        more = false; u32 h = 0, since = 0; vector<int> waiting; for (auto& v : pool) v.clear();
        for (size_t r = 0; r < row.size(); r++) {
            const Piece& P = pieces[row[r]]; const u32 begin = h; for (int k = P.from; k < P.to; k++) { Ins& n = ins[k]; n.host = h; h += 4 * (n.n + (n.wide ? 2 : 0)); if (P.hot) for (int q = 0; q < n.n; q++) if (far[n.first + q]) waiting.push_back(int(n.first) + q); }
            if (P.link >= 0) h += 4;
            if (r == middle) for (auto& e : relay) { e.second = h; h += 4; }
            since += h - begin; const bool goesOn = P.turned || (P.link < 0 && r + 1 < row.size() && row[r + 1] == row[r] + 1), lastHot = P.hot && (r + 1 == row.size() || !pieces[row[r + 1]].hot);
            if (!waiting.empty() && ((since > 12000 && !goesOn) || lastHot)) {
                std::map<int, u32> to; for (int q : waiting) { const int t = at(ops[q].to); auto e = to.find(t); if (e == to.end()) { e = to.emplace(t, h).first; pool[r].push_back(t); h += 4; } stubAt[q] = e->second; }
                waiting.clear(); since = 0;
            }
        }
        for (auto& P : pieces) for (int k = P.from; k < P.to; k++) { Ins& n = ins[k]; if (!n.wide) for (int q = 0; q < n.n; q++) { Op& o = ops[n.first + q]; if (o.kind != 2) continue; const int here = int(n.host + 4 * q);
            if (P.hot && far[n.first + q]) { if (int(stubAt[n.first + q]) - here > 32764) { far[n.first + q] = 0; n.wide = more = true; } continue; }
            const int d = int(ins[at(o.to)].host) - here; if (d > 32764 || d < -32768) { more = true; if (P.hot && !n.wide) far[n.first + q] = 1; else n.wide = true; } } }
        auto reach = [&](u32 here, int t) { if (!near(here, ins[t].host) && relay.emplace(t, 0).second) more = true; };
        for (auto& P : pieces) { for (int k = P.from; k < P.to; k++) { const Ins& n = ins[k]; for (int q = 0; q < n.n; q++) { const Op& o = ops[n.first + q]; if (o.kind == 1 || (o.kind == 2 && n.wide)) reach(n.host + 4 * q, at(o.to)); else if (o.kind == 2 && P.hot && far[n.first + q]) reach(u32(stubAt[n.first + q]), at(o.to)); } }
            if (P.link >= 0) reach(ins[P.to - 1].host, P.link); }
    }
    if (!relay.empty()) count["jumps in the middle for what is too far"] = int(relay.size());
    auto jump = [&](u32 here, int t) { u32 to = ins[t].host; if (!near(here, to)) { auto e = relay.find(t); to = e == relay.end() ? here : e->second; if (e == relay.end() || !near(here, to)) bad("a jump that does not get there"); } return to - here & 0x03FFFFFCu; };
    auto put = [&](u32 w, int k) { out.push_back(w); from.push_back(k); };
    for (size_t r = 0; r < row.size(); r++) { const Piece& P = pieces[row[r]];
        for (int k = P.from; k < P.to; k++) { const Ins& n = ins[k]; if (n.host != out.size() * 4) bad("a place is not where it was thought");
            for (int q = 0; q < n.n; q++) {
                const Op& o = ops[n.first + q]; const u32 here = u32(out.size()) * 4; const int of = by[n.first + q];
                if (!o.kind) put(o.w, of);
                else if (o.kind >= 5) {  // where the call before that place leaves the way back
                    const Ins& c = ins[at(o.to - 4)]; int links = 0; for (int z = 0; z < c.n; z++) { const Op& l = ops[c.first + z]; const u32 op = l.w >> 26; links += (op == 18 || op == 16 || (op == 19 && (l.w >> 1 & 0x3FF) != 150)) && l.w & 1; } const Op& e = ops[c.first + c.n - 1]; if (links != 1 || !(e.w & 1) || c.wide) bad("a call with more than one way back");
                    const u32 a = CODE_AT + c.host + 4 * c.n; put(o.w | (o.kind == 5 ? a >> 16 : a & 0xFFFF), of); }
                else if (o.kind >= 3) { const u32 a = CODE_AT + ins[at(o.to)].host; put(o.w | (o.kind == 3 ? a >> 16 : a & 0xFFFF), of); }
                else if (o.kind == 1) put(o.w | jump(here, at(o.to)), of);
                else if (!n.wide) { put(o.w | ((far[n.first + q] ? stubAt[n.first + q] : ins[at(o.to)].host) - here & 0xFFFCu), of); if (far[n.first + q]) count["branch by way of a jump"]++; }
                else { put((o.w & ~1u) | 8, of); put(0x48000008, of); put(0x48000000u | (o.w & 1) | jump(here + 8, at(o.to)), of); count["far branch"]++; }
            } }
        if (P.link >= 0) put(0x48000000u | jump(u32(out.size()) * 4, P.link), P.to - 1);
        if (r == middle) for (auto& e : relay) put(0x48000000u | (e.second == out.size() * 4 && near(e.second, ins[e.first].host) ? ins[e.first].host - e.second & 0x03FFFFFCu : (bad("a jump in the middle does not get there"), 0u)), P.to - 1);
        for (int t : pool[r]) put(0x48000000u | jump(u32(out.size()) * 4, t), P.to - 1);
        if (P.hot && (r + 1 == row.size() || !pieces[row[r + 1]].hot)) count["bytes in the row of what runs"] = int(out.size()) * 4;
    }
    for (const char* e : {"a jump that does not get there", "a jump in the middle does not get there"}) if (count.count(e)) { fprintf(stderr, "%s (%d times, %.1f MB)\n", e, count[e], out.size() * 4 / 1e6); exit(1); }
}
