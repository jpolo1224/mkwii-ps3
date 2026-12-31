// Small functions of the game's that it runs all the time, written for a PS3. The game's code comes here almost straight
// away (glue.S: ps3_fast_entry), without the whole context being kept: they take whole numbers and pointers only, and use
// no float that a function has to leave as it was. Their order is that of game::FAST (game_image.h).
#ifndef FAST_TEST
#include "game_image.h"
#include "../../tools/lift/chains.h"
#include "ps3_runtime.h"
#include <altivec.h>
#endif
#include <cstdint>
#include <cstring>

namespace {
using W = uint32_t __attribute__((may_alias));

// The game copies byte by byte, from the end when the target lies above the source
uint32_t copyOver(uint32_t to, uint32_t from, uint32_t n) { std::memmove(ram(to), ram(from), n); return to; }

// Fills memory. Whole lines of 128 bytes are made in the cache, without reading first what they held
uint32_t fillWith(uint32_t to, uint32_t with, uint32_t n) {
    uint8_t* d = ram(to); const uint32_t v = (with & 255) * 0x01010101u;
    if (n >= 16) {
        while (uintptr_t(d) & 3) { *d++ = uint8_t(v); n--; }
        while (uintptr_t(d) & 15 && n >= 4) { *reinterpret_cast<W*>(d) = v; d += 4; n -= 4; }
        if (n >= 128) {
            union { uint32_t w[4]; vector unsigned int v; } all = {{v, v, v, v}}; const vector unsigned int x = all.v;
            while (uintptr_t(d) & 127 && n >= 16) { vec_st(x, 0, reinterpret_cast<unsigned int*>(d)); d += 16; n -= 16; }
            for (; n >= 128; n -= 128, d += 128) {
                __asm__ volatile("dcbz 0,%0" : : "b"(d) : "memory");
                if (v) for (int i = 0; i < 128; i += 16) vec_st(x, i, reinterpret_cast<unsigned int*>(d));
            }
        }
        for (; n >= 4; n -= 4, d += 4) *reinterpret_cast<W*>(d) = v;
    }
    while (n--) *d++ = uint8_t(v);
    return to;
}

// Whole lines of 32 bytes to zero
uint32_t zero(uint32_t at, uint32_t n, uint32_t) { if (n) fillWith(at & ~31u, 0, ((at & 31) + n + 31) & ~31u); return 0; }

#ifndef FAST_TEST
// The game writes lines of the cache back: what the renderer made of that memory is out of date. The graphics commands
// written so far go over first, as for every other function of ours.
}
extern "C" void dirty_mark(uint32_t, uint32_t);
namespace {
uint32_t written(uint32_t at, uint32_t n, uint32_t) { ps3_drain_fifo(); if (n) dirty_mark(at, n); return 0; }
#else
uint32_t written(uint32_t, uint32_t, uint32_t) { return 0; }
#endif
}

uint32_t fast_concat(uint32_t, uint32_t, uint32_t), fast_inverse(uint32_t, uint32_t, uint32_t), fast_turn(uint32_t, uint32_t, uint32_t), fast_project(uint32_t, uint32_t, uint32_t), fast_normals(uint32_t, uint32_t, uint32_t), fast_concats(uint32_t, uint32_t, uint32_t, uint32_t),
    fast_echo(uint32_t, uint32_t), fast_blend(uint32_t, uint32_t, uint32_t, uint32_t), fast_angles(uint32_t, float, float, float); float fast_key4(uint32_t, float), fast_key6(uint32_t, float);   // fast_math.cpp
extern "C" void* const ps3_fast[] = {(void*)copyOver, (void*)fillWith, (void*)zero, (void*)written, (void*)written, (void*)written, (void*)written, (void*)fast_concat, (void*)fast_inverse, (void*)fast_turn, (void*)fast_project, (void*)fast_concats, (void*)fast_normals,
    (void*)fast_echo, (void*)fast_blend, (void*)fast_angles, (void*)fast_key4, (void*)fast_key6};
#ifndef FAST_TEST
using Hook = uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t); Hook fast_material;   // fast_draw.cpp
using Whole = uint64_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t); Whole fast_light_set, fast_skin, fast_bone_of, fast_mixed_bone, fast_bone, fast_shape_lists, fast_shape_draw;   // fast_big.cpp, fast_draw.cpp
extern "C" { uint32_t ps3_ours = 1;   // 0: the game does it all itself, for comparing (frames.cpp)
uint32_t ps3_hook_ways[1][6], ps3_big_ways[8][2], ps3_loop_ways[2][2]; };   // how often each piece of ours went which way since the last report (gx_front.cpp)
template <int N, Hook* F> uint32_t counted(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g, uint32_t h) { if (!ps3_ours) return 0; const uint32_t r = F(a, b, c, d, e, f, g, h); ps3_hook_ways[N][r]++; return r; }
extern "C" Hook* const ps3_hooks[] = {counted<0, fast_material>};   // in the order of game::HOOKS
template <int N, Whole* F> uint64_t noted(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g, uint32_t h, uint32_t i) { if (!ps3_ours) return ~0ull; const uint64_t r = F(a, b, c, d, e, f, g, h, i); ps3_big_ways[N][r != ~0ull]++; return r; }
uint64_t leave(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { ps3_quit("by the game"); }
// The lists of tools/lift/chains.h begin again. Each has its own part of the first cache, so that they do not push each other out of it.
uint64_t chains_begin(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    constexpr uint32_t N = sizeof game::CHAINS / sizeof game::CHAINS[0], EACH = game::CHAIN_BYTES; static uint8_t lists[(N + 1) * 2 * EACH] __attribute__((aligned(128)));
    static uint32_t begin; if (!begin) begin = (uint32_t(uintptr_t(lists)) + 2 * EACH - 1) & ~(2 * EACH - 1);
    for (uint32_t i = 0; i < N; i++) at(CTX + 0x900 + 4 * i) = begin + 2 * EACH * i + 128 * (i * 5 & 31);
    return ~0ull;
}
extern "C" Whole* const ps3_big[] = {noted<0, fast_light_set>, noted<1, fast_skin>, noted<2, fast_bone_of>, noted<3, fast_mixed_bone>, noted<4, fast_bone>, noted<5, fast_shape_lists>, noted<6, fast_shape_draw>, noted<7, fast_skin>, leave, leave, leave, chains_begin};   // in the order of game::BIG
using Turns = uint32_t(uint32_t*, uint32_t); Turns fast_all_bones, fast_shapes;
template <int N, Turns* F> uint32_t turned(uint32_t* r, uint32_t sp) {
    if (!ps3_ours) return *ram(r[(N == 0 ? 20 : 22) - 14]) == 1 ? 2 : 1;
    const uint32_t w = F(r, sp); ps3_loop_ways[N][w - 1]++; return w; }
extern "C" Turns* const ps3_loops[] = {turned<0, fast_all_bones>, turned<1, fast_shapes>};   // in the order of game::LOOPS
#endif
