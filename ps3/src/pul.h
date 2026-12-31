// The code of a Pulsar pack (Binaries/Code.pul), as its own loader puts it into the game (Kamek by Treeki; rr-pulsar's
// Loader/kamekLoader.cpp, GPL-3.0). The converter does it to the image it translates, the PS3 to the game's memory: the same
// file has to be there in both. A part for each region (P, E, J, K), each with its code and data in one piece, room for what
// begins as zeros, and a list of changes, to itself and to the game.
#pragma once
#include <cstdint>
#include <cstring>
#include "game_image.h"

namespace pul {
// Where a Wii has it too: the first thing the game's system heap gives out (the US version's). It has to be there: the pack
// looks at the game's instructions to see that nobody has changed them, its own hooks among those, whose words hold the way to it.
constexpr uint32_t BASE = 0x80394F60u, LAST = 0x8050BF60u;
struct Part { const uint8_t* at = nullptr; uint32_t size = 0, code = 0, bss = 0, first = 0, last = 0; };  // first, last: the functions to run at the start, a list
// region: 0 P, 1 E, 2 J, 3 K. False: not such a file, or none for that region.
inline bool find(const uint8_t* d, size_t n, int region, Part& p) {
    if (n < 0x30) return false;
    uint64_t at = 16; uint32_t size = 0; for (int i = 0; i < 4; i++) { const uint32_t s = game::be32(d + 4 * i); if (i < region) at += s; if (i == region) size = s; }
    if (size < 0x20 || at + size > n) return false;
    const uint8_t* h = d + at; if (game::be32(h) != 0x4B616D65u || (game::be32(h + 4) != 0x6B000002u && game::be32(h + 4) != 0x6B000003u)) return false;
    p.at = h; p.size = size; p.bss = game::be32(h + 8); p.code = game::be32(h + 12); p.first = game::be32(h + 16); p.last = game::be32(h + 20);
    return p.code <= size - 0x20 && p.first <= p.last && p.last <= p.code && !((p.last | p.first) & 3) && p.bss < 0x1000000u;
}
// On a Wii the pack's loader comes in twice (rr-pulsar's Base.xml): when the game has made its system heap, of which it asks room
// for the pack, and when the game's module has been put in, where it runs the pack's list of functions. Both are the last
// instruction of a function. Here two small programs stand there, in a gap of the game's first piece of code.
struct Way { uint32_t in, to; }; constexpr Way ROOM{0x802417DCu, 0x80004940u}, START{0x8000A3B4u, 0x80004A00u}; constexpr uint32_t COMES = 0x80004B00u, WAY_IN_IS = 0x4E800020u;  // COMES: ours (pack_pul.cpp)
constexpr uint32_t CALLERS = 0x80004C40u;  // the ways in for callers that are asked for (tools/lift/lift.cpp)
constexpr uint32_t SYSTEM_HEAP = 0x8029FD00u + 0x24u;
template <class Put> void starters(const Part& p, Put put) {
    const uint32_t a = BASE + p.first, b = BASE + p.last, n = p.code + p.bss;
    const uint32_t room[] = {0x9421FFE0u, 0x7C0802A6u, 0x90010024u, 0x90610008u, 0x9081000Cu,                    // r3 and r4 away
        0x3C600000u | (SYSTEM_HEAP + 0x8000u) >> 16, 0x80630000u | (SYSTEM_HEAP & 0xFFFFu), 0x81830000u, 0x818C0014u,  // the heap, and its way to give room
        0x3C800000u | n >> 16, 0x60840000u | (n & 0xFFFFu), 0x38A00020u, 0x7D8903A6u, 0x4E800421u,
        0x48000001u | ((COMES - (ROOM.to + 56)) & 0x03FFFFFCu), 0x80610008u, 0x8081000Cu, 0x80010024u, 0x7C0803A6u, 0x38210020u, 0x4E800020u};
    const uint32_t start[] = {0x9421FFE0u, 0x7C0802A6u, 0x90010024u, 0x93E1001Cu, 0x93C10018u, 0x90610014u, 0x90810010u,  // r31, r30, r3 and r4 away
        0x3FE00000u | a >> 16, 0x63FF0000u | (a & 0xFFFFu), 0x3FC00000u | b >> 16, 0x63DE0000u | (b & 0xFFFFu),
        0x7C1FF040u, 0x40800020u,                          // cmplw r31, r30; bge to the end
        0x819F0000u, 0x3BFF0004u, 0x280C0000u, 0x4182FFECu, 0x7D8903A6u, 0x4E800421u, 0x4BFFFFE0u,  // each one that is there
        0x80610014u, 0x80810010u, 0x83C10018u, 0x83E1001Cu, 0x80010024u, 0x7C0803A6u, 0x38210020u, 0x4E800020u};
    for (uint32_t i = 0; i < sizeof room / 4; i++) put(ROOM.to + 4 * i, room[i]);
    for (uint32_t i = 0; i < sizeof start / 4; i++) put(START.to + 4 * i, start[i]);
    put(COMES, 0x4E800020u); for (const Way& w : {ROOM, START}) put(w.in, 0x48000000u | ((w.to - w.in) & 0x03FFFFFCu));
}
// At the start it changes one instruction of the US version by itself, to leave out a notice about ages. Nothing can change
// code while it runs here: that is done at once, and the instruction that would is taken out.
constexpr uint32_t NOTICE = 0x80604094u, NOTICE_IS = 0x3C608038u, NOTICE_GONE = 0x4800001Cu;
constexpr uint32_t NOTICE_HOOK[] = {0x3C608000u, 0x88030003u, 0x2C000045u, 0x4C820020u, 0x3C804800u, 0x3C608060u, 0x3804001Cu, 0x90034094u, 0x4E800020u};
inline uint32_t notice(const uint8_t* code, uint32_t n) {  // where in the pack that is, ~0 when it is not there
    for (uint32_t o = 0; o + sizeof NOTICE_HOOK <= n; o += 4) { uint32_t k = 0; while (k < 9 && game::be32(code + o + 4 * k) == NOTICE_HOOK[k]) k++; if (k == 9) return o + 28; } return ~0u;
}
// The changes, one after the other: each(address, bytes, value, pointer): so many bytes there become that; pointer: it is an address.
// Which: 1 the pack itself and the game's main program, 2 what lies in the module, from `module` on (it is loaded later), 3 all.
// now(address, bytes) says what is there. False: the list is not understood.
template <class Each, class Now> bool changes(const Part& p, uint32_t base, uint32_t module, int which, Each each, Now now) {
    const uint8_t *q = p.at + 0x20 + p.code, *const end = p.at + p.size;
    const auto place = [&](uint32_t a) { return a & 0x80000000u ? a : base + a; };
    while (end - q >= 4) {
        const uint32_t w = game::be32(q), kind = w >> 24; uint32_t a = w & 0xFFFFFFu; q += 4; const bool far = a == 0xFFFFFEu;
        if (far) { if (end - q < 4) return false; a = game::be32(q); q += 4; } else a += base;
        const bool two = kind >= 35 && kind <= 38; if (end - q < (two ? 8 : 4)) return false;
        const uint32_t v = game::be32(q), was = two ? game::be32(q + 4) : 0; q += two ? 8 : 4;
        const bool late = far && a >= module; const bool on = which & (late ? 2 : 1); const uint32_t to = place(v);
        switch (kind) {
            case 1: if (on) each(a, 4, to, true); break;
            case 4: if (on) each(a, 2, to & 0xFFFF, false); break;
            case 5: if (on) each(a, 2, to >> 16, false); break;
            case 6: if (on) each(a, 2, (to + 0x8000) >> 16, false); break;
            case 10: if (on) each(a, 4, (now(a, 4) & 0xFC000003u) | ((to - a) & 0x03FFFFFCu), false); break;
            case 32: if (on) each(a, 4, v, false); break;
            case 33: if (on) each(a, 2, v & 0xFFFF, false); break;
            case 34: if (on) each(a, 1, v & 0xFF, false); break;
            case 35: if (on && now(a, 4) == was) each(a, 4, to, true); break;
            case 36: if (on && now(a, 4) == was) each(a, 4, v, false); break;
            case 37: if (on && now(a, 2) == (was & 0xFFFF)) each(a, 2, v & 0xFFFF, false); break;
            case 38: if (on && now(a, 1) == (was & 0xFF)) each(a, 1, v & 0xFF, false); break;
            case 64: case 65: if (on) each(a, 4, 0x48000000u | (kind & 1) | ((to - a) & 0x03FFFFFCu), false); break;
            default: return false;
        }
    }
    return q == end;
}

// ---- what a WWFC server sends before it lets the game on (wfc-patcher-wii's payload: include/wwfcTypes.h, WiiLink's licence). The pack
// gets it into a room of 128 KB of its own, looks at its signature and runs it. Here its code is in the program already, made of
// the same file, for the upper half of that room, which the pack then must not clear; when it has come it is compared with ours.
constexpr uint32_t WFC_ROOM = 0x8041A360u, WFC_AT = WFC_ROOM + 0x10000u, WFC_MOST = 0x10000u, WFC_IN = 0x80004B20u, WFC_COMES = 0x80004B80u;
constexpr uint32_t WFC_HERE[][2] = {{0x803C8494u, 0x3CA00002u}, {0x803C839Cu, 0x4E800421u}, {0x803C8488u, 0x3863A360u}}, WFC_HALF = 0x3CA00001u;  // lis r5, 2 (how much it clears); bctrl (it runs it); where the room is
struct Wfc { uint32_t size = 0, got = 0, fixes = 0, patch = 0, patches = 0, text = 0, end = 0, start = 0; };
inline bool payload(const uint8_t* d, size_t n, Wfc& q) {
    const auto w = [&](uint32_t o) { return game::be32(d + o); };
    if (n < 0x200 || n > WFC_MOST || n & 3 || std::memcmp(d, "WWFC/Payload", 12) || w(12) != n || w(0x130) != 3 || std::memcmp(d + 0x138, "RMCED00", 8)) return false;
    q.size = uint32_t(n); q.got = w(0x148); q.fixes = w(0x154); q.patch = w(0x158); q.patches = w(0x15C); const uint32_t more = w(0x1A0);
    if (w(0x14C) != w(0x150) || q.got > q.fixes || q.patch > q.patches || q.patches > n || !more || more + 16 > n || w(more) != 1) return false;
    q.start = w(more + 4); q.text = w(more + 8); q.end = w(more + 12); return q.text < q.end && q.end <= n && q.start >= q.text && q.start < q.end && !((q.text | q.end | q.start) & 3);
}
// Its table of addresses, for where it lies
inline void settle(uint8_t* d, const Wfc& q) {
    const auto to = [&](uint32_t o) { const uint32_t v = game::be32(d + o); if (!(v & 0x80000000u)) game::put32(d + o, v + WFC_AT); };
    const uint32_t middle = game::be32(d + 0x14C); for (uint32_t o = q.got; o < middle; o += 4) to(o); for (uint32_t o = middle; o < q.fixes; o += 4) { const uint32_t at = game::be32(d + o); if (at + 4 <= q.size) to(at); }
}
// Its changes: each(address, kind, bytes, value, how many). 0: these bytes; 1 to 5: a jump or call to `value`; 6: that address
template <class Each> bool patches(const uint8_t* d, const Wfc& q, Each each) {
    for (uint32_t o = q.patch; o + 16 <= q.patches; o += 16) {
        const uint32_t a = game::be32(d + o + 4), x = game::be32(d + o + 8), n = game::be32(d + o + 12); const int kind = d[o + 1]; if (d[o] & 0x10 || !a) continue;
        if (kind == 2 || kind > 6 || (kind == 0 && (x >= q.size || n > q.size - x))) return false;
        if (!each(a, kind, d + (kind ? 0 : x), x & 0x80000000u ? x : WFC_AT + x, n)) return false; } return true;
}
template <class Put> void wfcStarter(const Wfc& q, Put put) {  // r3: where the pack has it. Ours says whether it is the one, then its own first function
    const uint32_t c[] = {0x9421FFE0u, 0x7C0802A6u, 0x90010024u, 0x48000001u | ((WFC_COMES - (WFC_IN + 12)) & 0x03FFFFFCu), 0x2C030000u, 0x40820010u,
        0x3C600000u | WFC_AT >> 16, 0x60630000u | (WFC_AT & 0xFFFFu), 0x48000001u | ((WFC_AT + q.start - (WFC_IN + 32)) & 0x03FFFFFCu), 0x80010024u, 0x7C0803A6u, 0x38210020u, 0x4E800020u};
    for (uint32_t i = 0; i < sizeof c / 4; i++) put(WFC_IN + 4 * i, c[i]); put(WFC_COMES, 0x4E800020u);
}
}
