// What the game does before it draws a shape: it sets up the material, its channels and texture places and the shape itself,
// and leaves out what the graphics chip holds already. The game does that
// byte by byte with hundreds of small calls. Here it is in one go: the same words to the graphics commands, the same
// memory behind it. tools/lift/frame.cpp holds it against the game's own instructions.
#ifndef FAST_TEST
#include "game_image.h"
#include "ps3_runtime.h"
#include <cstdint>
#endif

namespace {
#ifndef FAST_TEST
using W4 = uint32_t __attribute__((may_alias, aligned(1))); using W2 = uint16_t __attribute__((may_alias, aligned(1)));
inline uint32_t r32(uint32_t a) { return *reinterpret_cast<const W4*>(uintptr_t(a)); }
inline uint32_t r16(uint32_t a) { return *reinterpret_cast<const W2*>(uintptr_t(a)); }
inline uint32_t r8(uint32_t a) { return *reinterpret_cast<const uint8_t*>(uintptr_t(a)); }
inline void w32(uint32_t a, uint32_t v) { *reinterpret_cast<W4*>(uintptr_t(a)) = v; }
inline void w16(uint32_t a, uint32_t v) { *reinterpret_cast<W2*>(uintptr_t(a)) = uint16_t(v); }
inline void w8(uint32_t a, uint32_t v) { *reinterpret_cast<uint8_t*>(uintptr_t(a)) = uint8_t(v); }
inline void soon(uint32_t a) { __builtin_prefetch(reinterpret_cast<const void*>(uintptr_t(a))); }
// The graphics commands
struct Fifo {
    uint8_t* p; Fifo(uint8_t* q) : p(q) {} Fifo() : p(reinterpret_cast<uint8_t*>(uintptr_t(at(FIFO)))) {}
    void end() { at(FIFO) = uint32_t(uintptr_t(p)); }
    void b(uint32_t v) { *p++ = uint8_t(v); }
    void h(uint32_t v) { *reinterpret_cast<W2*>(p) = uint16_t(v); p += 2; }
    void w(uint32_t v) { *reinterpret_cast<W4*>(p) = v; p += 4; }
    void bp(uint32_t v) { p[0] = 0x61; *reinterpret_cast<W4*>(p + 1) = v; p += 5; }
    void xf(uint32_t reg, uint32_t v) { p[0] = 0x10; *reinterpret_cast<W4*>(p + 1) = reg; *reinterpret_cast<W4*>(p + 5) = v; p += 9; }  // one word
};
// Where the commands go on is handed over and given back as it is, not by reference: as one of a caller's variables it would
// lie in memory, and every word written would first read back where the last one ended, which a PS3 waits 40 cycles for.
using Place = uint8_t*; inline Place place(Fifo& f) { return f.p; } inline void back(Fifo& f, Place p) { f.p = p; }
#define TAKE Fifo f(at_)
#else
using Place = Fifo*; inline Place place(Fifo& f) { return &f; } inline void back(Fifo&, Place) {}
#define TAKE Fifo& f = *at_
#endif
#define ALWAYS inline __attribute__((always_inline))

// Where the game remembers what the chip holds. +0 texture coordinates, channels, steps, indirect steps (a byte each); +4 which
// sides are left out; +8 how much of these has gone to the chip; +12 the same for the sizes at +16 (by texture) and +48 (by
// coordinate), +112 which texture a coordinate is for; textures at +128, palettes at +416, a shape's formats at +516, the kinds
// of texture places at +528; fog at +2624 and lights at +4168
constexpr uint32_t S = 0x802B3CC0u, GX = game::GX_STATE, LISTS = game::SDA - 27328, NORMALS = game::SDA - 27324, STILL = game::SDA - 27320, STEPS = game::SDA - 27316, DEPTH = game::SDA - 27304;
constexpr uint32_t REGION_OF_TEXTURE = 0x80060B40u, REGIONS = 0x802B3870u, REGION_OF_PALETTE = 0x8016B4F0u, STEP_SIZES = 0x80247148u;   // the library's own choice of texture memory

inline uint32_t numbers() { const uint32_t w = r32(S); return ((w >> 8 & 255) - 1) << 10 | (w & 255) << 16 | (w >> 16 & 255) << 4 | w >> 24; }
inline uint32_t sides() { const uint32_t c = r32(S + 4); return (c >> 1 & 1) | (c << 1 & 2); }
ALWAYS void part(Fifo& f) { const uint32_t n = r32(S + 8); if ((n & 7) != 6) return; f.bp(0xFE07FC3Fu); f.bp(numbers() | sides() << 14); w32(S + 8, n | 1); }
ALWAYS void full(Fifo& f) {
    const uint32_t n = r32(S + 8); if (!(n & 4) || (n & 3) == 3) return;
    f.bp(0xFE07FC3Fu); f.bp(numbers() | sides() << 14); const uint32_t w = r32(S); f.xf(0x1009, w >> 16 & 255); f.xf(0x103F, w >> 24); w32(S + 8, n | 3);
}
Place sizes_(Place at_) {
    TAKE;
    const uint32_t n = r32(S + 12); if ((n & 3) != 2) return place(f); const uint32_t many = r8(S); if (!many) return place(f);
    for (uint32_t i = 0; i < many; i++) {
        const uint32_t t = r8(S + 112 + i); if (t == 255) continue;
        const uint32_t w = r16(S + 16 + 4 * t), h = r16(S + 18 + 4 * t); w16(S + 48 + 8 * i, w); w16(S + 50 + 8 * i, h);
        f.bp(0xFE03FFFFu); f.bp((w - 1) | (48 + 2 * i) << 24); f.bp((h - 1) | (49 + 2 * i) << 24);
    }
    w32(S + 12, n | 1);
    return place(f);
}
ALWAYS void sizes(Fifo& f) { back(f, sizes_(place(f))); }
// The size of a texture for the coordinate that goes with it, by the game's graphics library
ALWAYS void size_of(Fifo& f, uint32_t gx, uint32_t map, uint32_t coord) {
    const uint32_t image = r32(gx + 1380 + 4 * map), mode = r32(gx + 1412 + 4 * map);
    const uint32_t s = (r32(gx + 264 + 4 * coord) & 0xFFFE0000u) | (image & 1023) | ((mode & 3) == 1) << 16, t = (r32(gx + 296 + 4 * coord) & 0xFFFE0000u) | (image >> 10 & 1023) | ((mode >> 2 & 3) == 1) << 16;
    w32(gx + 264 + 4 * coord, s); w32(gx + 296 + 4 * coord, t); f.bp(s); f.bp(t); w16(gx + 2, 0);
}
Place flush_(Place at_, uint32_t gx) {
    TAKE;
    const uint32_t manual = r32(gx + 1508);
    if (r32(gx + 1532) & 1 && manual != 255) {
        const uint32_t mode = r32(gx + 596), steps = (mode >> 10 & 15) + 1, extra = mode >> 16 & 7, from = r32(gx + 368);
        for (uint32_t i = 0; i < extra; i++) { const uint32_t map = i < 4 ? from >> 6 * i & 7 : 0, coord = i < 4 ? from >> (6 * i + 3) & 7 : 0; if (!(manual >> coord & 1)) size_of(f, gx, map, coord); }
        const uint32_t used = r32(gx + 1512);
        for (uint32_t i = 0; i < steps; i++) {
            const uint32_t map = r32(gx + 1444 + 4 * i) & ~0x100u, coord = r32(gx + 336 + 4 * (i >> 1)) >> (i & 1 ? 15 : 3) & 7;
            if (map != 255 && !(manual >> coord & 1) && used >> i & 1) size_of(f, gx, map, coord);
        }
    }
    w32(gx + 1532, 0);
    return place(f);
}
ALWAYS void flush(Fifo& f, uint32_t gx) { back(f, flush_(place(f), gx)); }
// A list of commands. After the graphics library was used (so) it wants its say first, as in GXCallDisplayList
Place list_(Place at_, uint32_t at, uint32_t size, uint32_t so) {
    TAKE;
    if (so) {
        const uint32_t gx = r32(GX); if (r32(gx + 1532)) flush(f, gx);
        if (!r32(gx)) { const uint32_t each = r16(gx + 4), n = each * r16(gx + 6); f.b(0x98); f.h(each); if (n) for (uint32_t k = (n + 3) >> 2; k; k--) f.w(0); w16(gx + 2, 1); }
    }
    f.b(0x40); f.w(at); f.w(size);
    return place(f);
}
ALWAYS void list(Fifo& f, uint32_t at, uint32_t size, uint32_t so) { back(f, list_(place(f), at, size, so)); }
inline uint32_t taken() { const uint32_t so = r8(LISTS); if (so) w8(LISTS, 0); return so; }
inline uint32_t id(uint32_t first, uint32_t k) { return (first + (k & 3) + (k & 4) * 8) << 24; }

Place texture_(Place at_, uint32_t gx, uint32_t o, uint32_t k) {
    TAKE;
    const uint32_t kind = r32(o + 20), many = r8(o + 31), region = REGIONS + 16 * k + (kind == 6 ? 512 : kind >= 8 && kind <= 10 ? 256 : 0) + (many & 1 ? 128 : 0);
    const uint32_t a = (r32(o) & 0xFFFFFF) | id(0x80, k), b = (r32(o + 4) & 0xFFFFFF) | id(0x84, k), c = (r32(o + 8) & 0xFFFFFF) | id(0x88, k), d = (r32(o + 12) & 0xFFFFFF) | id(0x94, k), e = (r32(region) & 0xFFFFFF) | id(0x8C, k), g = (r32(region + 4) & 0xFFFFFF) | id(0x90, k);
    f.bp(a); f.bp(b); f.bp(c); f.bp(e); f.bp(g); f.bp(d); w32(o, a); w32(o + 4, b); w32(o + 8, c); w32(region, e); w32(region + 4, g); w32(o + 12, d);
    if (!(many & 2)) { const uint32_t t = gx + 984 + 16 * r32(o + 24), v = (r32(t + 4) & 0xFFFFFF) | id(0x98, k); w32(t + 4, v); f.bp(v); }
    w32(gx + 1380 + 4 * k, c); w32(gx + 1412 + 4 * k, a); w32(gx + 1532, r32(gx + 1532) | 1); w16(gx + 2, 0);
    return place(f);
}
ALWAYS void texture(Fifo& f, uint32_t gx, uint32_t o, uint32_t k) { back(f, texture_(place(f), gx, o, k)); }
Place textures_(Place at_, uint32_t gx, uint32_t from) {
    TAKE;
    uint32_t valid = r8(S + 384); uint32_t all = r32(from) & 255;
    for (uint32_t k = 0; all; k++, all >>= 1) if (all & 1) {
        const uint32_t o = from + 4 + 32 * k, have = S + 128 + 32 * k; uint32_t v[8]; for (int i = 0; i < 8; i++) v[i] = r32(o + 4 * i);
        if (valid >> k & 1) { uint32_t other = 0; for (int i = 0; i < 8; i++) other |= v[i] ^ r32(have + 4 * i); if (!other) continue; }
        valid |= 1u << k; w8(S + 384, valid); for (int i = 0; i < 8; i++) w32(have + 4 * i, v[i]);
        texture(f, gx, o, k); w16(S + 16 + 4 * k, (v[2] & 1023) + 1); w16(S + 18 + 4 * k, (v[2] >> 10 & 1023) + 1); w32(S + 12, (r32(S + 12) | 2) & ~1u);
    }
    w8(LISTS, 1);
    return place(f);
}
ALWAYS void textures(Fifo& f, uint32_t gx, uint32_t from) { back(f, textures_(place(f), gx, from)); }
Place palettes_(Place at_, uint32_t gx, uint32_t from) {
    TAKE;
    uint32_t valid = r16(S + 512); uint32_t all = r32(from) & 255;
    for (uint32_t k = 0; all; k++, all >>= 1) if (all & 1) {
        const uint32_t o = from + 4 + 12 * k, have = S + 416 + 12 * k; uint32_t a = r32(o); const uint32_t b = r32(o + 4), c = r32(o + 8);
        if (valid >> k & 1 && !((a ^ r32(have)) | (b ^ r32(have + 4)) | (c ^ r32(have + 8)))) continue;
        valid |= 1u << k; w16(S + 512, valid); w32(have, a); w32(have + 4, b); w32(have + 8, c);
        const uint32_t region = gx + 984 + 16 * k, wait = r32(gx + 372), to = r32(region); f.bp(wait); f.bp(b); f.bp(to); f.bp(wait); w16(gx + 2, 0);
        a = (a & ~1023u) | (to & 1023); w32(region + 4, a); w32(region + 8, b); w32(region + 12, c); w32(o, a); w8(S + 384, r8(S + 384) & ~(1u << k));
    }
    w8(LISTS, 1);
    return place(f);
}
ALWAYS void palettes(Fifo& f, uint32_t gx, uint32_t from) { back(f, palettes_(place(f), gx, from)); }

// Fog: what the chip is given for it, by what it was made from the last time. 32: none
struct Fogs { uint32_t from[6], to[5]; } s_fog[33];
inline uint32_t bits(float x) { union { float f; uint32_t u; } v; v.f = x; return v.u; }
inline float real(uint32_t x) { union { uint32_t u; float f; } v; v.u = x; return v.f; }
void make(Fogs& o) {
    const float from = real(o.from[1]), to = real(o.from[2]), near = real(o.from[3]), far = real(o.from[4]); const uint32_t kind = o.from[0], flat = kind >> 3 & 1; float a = 0, c = 0; uint32_t b = 0, e = 0;
    if (flat) { if (far != near && to != from) { const float k = 1.0f / (to - from); a = k * (far - near); c = k * (from - near); } }
    else {
        float x = 0, y = 0.5f, z = 0;
        if (far != near && to != from) { const float r = far - near, s = to - from, p = far * near; y = far / r; const float q = r * s; z = from / s; x = p / q; }
        int n = 0; while (y > 1.0f) { y *= 0.5f; n++; } while (y > 0.0f && y < 0.5f) { y *= 2.0f; n--; }
        const uint32_t by = uint32_t(n + 1) & 63; a = x / float(int32_t(by < 32 ? 1u << by : 0)); const float m = 8388638.0f * y; const uint32_t mant = m < 0 || m != m ? 0 : m >= 4294967296.0f ? 0xFFFFFFFFu : uint32_t(uint64_t(m));
        b = 239u << 24 | (mant & 0xFFFFFF); e = 240u << 24 | (uint32_t(n + 1) & 31); c = z;
    }
    o.to[0] = 238u << 24 | (bits(a) >> 12 & 0xFFFFF); o.to[1] = b; o.to[2] = e; o.to[3] = 241u << 24 | (kind & 7) << 21 | flat << 20 | (bits(c) >> 12 & 0xFFFFF); o.to[4] = 242u << 24 | o.from[5] >> 8;
}
Place fog_(Place at_, uint32_t gx, int32_t which) {
    TAKE;
    const uint32_t F = S + 2624, n = r32(F); if ((n & 3) == 3 && int32_t(r32(F + 4)) == which) return place(f);
    const bool any = which >= 0 && which < 32; const uint32_t o = F + 8 + 48 * uint32_t(which); uint32_t v[6] = {0, 0, 0, 0, 0, 0};
    if (any) { for (int i = 0; i < 6; i++) v[i] = r32(o + 4 * i);
        if (v[0]) { const uint32_t on = r8(o + 24), mid = r16(o + 26);
            if (on) for (uint32_t i = 0; i < 5; i++) f.bp((233 + i) << 24 | (r16(o + 30 + 4 * i) & 0xFFF) << 12 | (r16(o + 28 + 4 * i) & 0xFFF));
            f.bp(232u << 24 | (mid + 342 & 1023) | (on << 10 & 1024)); w16(gx + 2, 0); } }
    Fogs& k = s_fog[any ? which : 32]; uint32_t other = !k.to[0]; for (int i = 0; i < 6; i++) other |= k.from[i] ^ v[i];
    if (other) { for (int i = 0; i < 6; i++) k.from[i] = v[i]; make(k); }
    for (int i = 0; i < 5; i++) f.bp(k.to[i]);
    w16(gx + 2, 0); w32(F + 4, uint32_t(which)); w32(F, n | 3);
    return place(f);
}
ALWAYS void fog(Fifo& f, uint32_t gx, int32_t which) { back(f, fog_(place(f), gx, which)); }

// Two colours multiplied, 255 for one: a half and a 255th of the product, as the game rounds it
inline uint32_t both(uint32_t a, uint32_t b) {
    if (a == 0xFFFFFFFFu) return b; if (b == 0xFFFFFFFFu) return a; uint32_t r = 0;
    for (int s = 24; s >= 0; s -= 8) { const uint32_t v = (a >> s & 255) * (b >> s & 255) + 128; r |= (v + (v >> 8)) >> 8 << s; } return r;
}
inline uint32_t lit(uint32_t v, uint32_t lights, bool twice) { return (v & (twice ? 0xFFFF87C1u : 0xFFFF87C3u)) | (lights << 2 & 0x3C) | (lights << 7 & 0x7800); }

inline uint32_t own(uint32_t other, uint32_t k, uint32_t usual) { const uint32_t v = other ? r32(other + k) : 0; return v ? v : usual; }
}

// ---- where a texture lies on its shape (80063370): the matrix the graphics chip gets for it
namespace {
#ifndef FAST_TEST
using F4 = float __attribute__((may_alias, aligned(1)));
ALWAYS float rf(uint32_t a) { return *reinterpret_cast<const F4*>(uintptr_t(a)); }
ALWAYS void wf(Fifo& f, float v) { *reinterpret_cast<F4*>(f.p) = v; f.p += 4; }
#else
ALWAYS float rf(uint32_t a) { const uint32_t w = r32(a); float v; __builtin_memcpy(&v, &w, 4); return v; }
ALWAYS void wf(Fifo& f, float v) { uint32_t w; __builtin_memcpy(&w, &v, 4); f.w(w); }
#endif
ALWAYS float fused(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
constexpr uint32_t WAYS = 0x802B3F00u, BY_DIRECTION = 0x80060FE0u;   // what makes a texture's first matrix, by its kind

// The two rows of moved, sized and turned. what: size, turn, place (20 bytes); has: 1 size, 2 turn, 4 place left out
ALWAYS void moved(float* m, uint32_t what, uint32_t has) {
    float c = 1, s = 0; m[2] = m[6] = 0;
    if (!(has & 2)) {
        const float x = 0.7111111283302307f * rf(what + 8); float a = __builtin_fabsf(x); while (a > 65536.0f) a -= 65536.0f;
        const int32_t n = a >= 65535.0f ? 65535 : int32_t(a); const float by = a - float(n); const uint32_t e = game::SINES + (n & 255) * 16;
        s = fused(rf(e + 8), by, rf(e)); c = fused(rf(e + 12), by, rf(e + 4)); if (x < 0) s = -s;
    }
    const float sx = rf(what), sy = rf(what + 4), tx = rf(what + 12), ty = rf(what + 16);
    switch (has) {
    case 0: { const float a = 0.5f * s - 0.5f, b = -0.5f * c; m[0] = sx * c; m[1] = sx * s; m[3] = sx * ((b - a) - tx); m[4] = -sy * s; m[5] = sy * c; m[7] = 1.0f + sy * (ty + (b + a)); break; }
    case 1: { const float a = 0.5f - 0.5f * c, b = 0.5f * s; m[0] = c; m[1] = s; m[3] = (a - b) - tx; m[4] = -s; m[5] = c; m[7] = ty + (a + b); break; }
    case 2: m[0] = sx; m[1] = 0; m[3] = -sx * tx; m[4] = 0; m[5] = sy; m[7] = 1.0f + sy * (ty - 1.0f); break;
    case 3: m[0] = 1; m[1] = 0; m[3] = -tx; m[4] = 0; m[5] = 1; m[7] = ty; break;
    case 4: { const float a = sy * c, b = sy * s, d = sx * c, e = sx * s; m[0] = d; m[1] = e; m[3] = -0.5f * ((e + d) - sx); m[4] = -b; m[5] = a; m[7] = 1.0f + 0.5f * ((b - a) - sy); break; }
    case 5: { const float a = 0.5f - 0.5f * c, b = 0.5f * s; m[0] = c; m[1] = s; m[3] = a - b; m[4] = -s; m[5] = c; m[7] = a + b; break; }
    case 6: m[0] = sx; m[1] = 0; m[3] = 0; m[4] = 0; m[5] = sy; m[7] = 1.0f - sy; break;
    default: m[0] = 1; m[1] = 0; m[3] = 0; m[4] = 0; m[5] = 1; m[7] = 0;
    }
}
// One matrix after another, as the game's PSMTXConcat
ALWAYS void after(float* to, const float* a, const float* b) {
    for (int r = 0; r < 12; r += 4) for (int k = 0; k < 4; k++) { const float v = fused(b[8 + k], a[r + 2], fused(b[4 + k], a[r + 1], b[k] * a[r])); to[r + k] = k < 2 ? v : fused(k == 3 ? 1.0f : 0.0f, a[r + 3], v); }
}
ALWAYS void matrix(float* m, uint32_t a) { for (uint32_t i = 0; i < 12; i++) m[i] = rf(a + 4 * i); }

// Whether ours can do all eight. p: the material's texture places
bool lies_ours(uint32_t p) {
    uint32_t has = r32(p); if (r32(p + 4)) return false;                        // only the kind of turning Maya has
    for (uint32_t i = 0; has; i++, has >>= 4) if (has & 1) {
        const uint32_t e = p + 52 * i, way = r8(e + 170); if (!(r8(e + 171) & 1)) return false; if (!way) continue;   // a matrix of its own
        if (way != 1 || r32(WAYS + 8) != BY_DIRECTION) return false;
        if (r8(e + 168) < 32 ? !(r16(game::CAMERAS) & 1) : r8(e + 169) < 128) return false;   // by a camera, which needs the way back of the one in use; by a light
    }
    return true;
}
Place lies_(Place at_, uint32_t p) {
    TAKE; const uint32_t has = r32(p); uint32_t still = r32(STILL);
    for (uint32_t i = 0; i < 8; i++) {
        if (!(has >> 4 * i & 1)) { w32(S + 528 + 4 * i, 0); continue; }
        const uint32_t e = p + 52 * i, way = r8(e + 170), left = has >> (4 * i + 1) & 7; const bool same = (has >> 4 * i & 15) == 15; w32(S + 528 + 4 * i, way ? r32(WAYS + 8 * way + 4) : 0);
        if (!way && same) {
            if (still >> i & 1) continue; still |= 1u << i;
            f.b(0x10); f.w(11 << 16 | (1280 + 12 * i)); for (uint32_t q = 0; q < 12; q++) f.w(q == 0 || q == 5 || q == 10 ? 0x3F800000u : 0); continue;
        }
        float m[12], t[12]; still &= ~(1u << i);
        if (!way) { moved(m, p + 8 + 20 * i, left); m[8] = m[9] = m[11] = 0; m[10] = 1; }
        else {
            const uint32_t v = r8(e + 168), now = game::CAMERAS + 5172 + 48 * r16(game::CAMERAS + 2); matrix(m, now);
            if (v < 32) { float a[12], b[12]; matrix(a, game::CAMERAS + 52 + 48 * v); matrix(b, game::CAMERAS + 4); after(t, a, b); t[3] = t[7] = t[11] = 0; for (int q = 0; q < 12; q++) a[q] = m[q]; after(m, a, t); }
            if (!same) { float a[12]; moved(a, p + 8 + 20 * i, left); a[8] = a[9] = a[11] = 0; a[10] = 1; float w = a[2]; a[2] = a[3]; a[3] = w; w = a[6]; a[6] = a[7]; a[7] = w; after(t, a, m); for (int q = 0; q < 12; q++) m[q] = t[q]; }
        }
        f.b(0x10); f.w(11 << 16 | (1280 + 12 * i)); for (uint32_t q = 0; q < 12; q++) wf(f, m[q]);
    }
    w32(STILL, still); return place(f);
}
}

// A shape's formats, unless the chip has them (80063620)
namespace { ALWAYS void shape_lists(Fifo& f, uint32_t s) {
    sizes(f); full(f); const uint32_t a = r32(s + 12), b = r32(s + 16), c = r32(s + 20); const bool same = !((a ^ r32(S + 516)) | (b ^ r32(S + 520)) | (c ^ r32(S + 524)));
    if (!same) { w32(S + 516, a); w32(S + 520, b); w32(S + 524, c); }
    const uint32_t so = taken(), off = r32(s + 32), at = off ? s + 24 + off : 0, size = r32(s + 28); if (same) list(f, at + 32, size - 32, so); else list(f, at, size, so);
} }
uint64_t fast_shape_lists(uint32_t shapeAt, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    const uint32_t s = r32(shapeAt); if (!s) return 0; if (r32(r32(GX) + 1532) & ~1u) return ~0ull;
    Fifo f; shape_lists(f, s); f.end(); return 0;
}
// The shape itself (800637D0), when it lies where its node says. False: the game's
namespace { inline bool shape_ours(uint32_t gx, uint32_t s, uint32_t& kinds) {
    if (r32(gx + 1532) & ~1u) return false; kinds = 0;   // a shape of many: the corners say themselves which bone's matrix they want
    if (!(r32(s + 8) >> 31)) for (int i = 7; i >= 0; i--) { const uint32_t t = r32(S + 528 + 4 * i); kinds = kinds << 1 | uint32_t(t == 1) << 8 | uint32_t(t == 2); } if (kinds >> 8 && !r32(S + 564)) return false;
    return true;
}
Place shape_draw_(Place at_, uint32_t s, uint32_t kinds) {
    TAKE;
    const uint32_t node = r32(s + 8); const bool many = node >> 31;
    sizes(f);
    if (many) { if (!r8(NORMALS)) kinds = 0; }
    else {
        f.b(0x20); f.w((node & 0xFFFF) << 16 | 11 << 12); if (r32(s + 48) & 0x400) { f.b(0x28); f.w((node & 0xFFFF) << 16 | 8 << 12 | 1024); }
    }
    if (kinds) {
        // by direction: the shape's normals, one matrix for each such texture
        const uint32_t n = r32(S + 564) + 36 * (node & 0xFFFF); if (!many) for (uint32_t i = 0; i < 8; i++) if (kinds >> (8 + i) & 1) { f.b(0x10); f.w(11 << 16 | (120 + 12 * i)); for (uint32_t q = 0; q < 36; q += 12) { f.w(r32(n + q)); f.w(r32(n + q + 4)); f.w(r32(n + q + 8)); f.w(0); } }
        uint32_t lo = 0, hi = 0, left = kinds << 16; for (int i = 7; i >= 0; i--, left <<= 1) { const uint32_t v = left & 0x800000 ? 0 : int32_t(left) < 0 ? 30 + 3 * i : 60; if (i < 4) lo = lo << 6 | v; else hi = hi << 6 | v; }   // a shift by a number that is not known before costs a PS3 eleven cycles
        f.b(0x10); f.h(1); f.h(0x1018); f.w(lo << 6); f.w(hi); w8(NORMALS, 0);
    } else if (!r8(NORMALS)) {
        f.b(8); f.b(0x30); f.w(0x3CF3CF00u); f.b(8); f.b(0x40); f.w(0x00F3CF3Cu); f.b(0x10); f.h(1); f.h(0x1018); f.w(0x3CF3CF00u); f.w(0x00F3CF3Cu); w8(NORMALS, 1);
    }
    full(f); { const uint32_t so = taken(), off = r32(s + 44); list(f, off ? s + 36 + off : 0, r32(s + 40), so); }
    if (many) w8(NORMALS, 0);
    return place(f);
}
ALWAYS void shape_draw(Fifo& f, uint32_t s, uint32_t kinds) { back(f, shape_draw_(place(f), s, kinds)); } }
uint64_t fast_shape_draw(uint32_t shapeAt, uint32_t view, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    const uint32_t s = r32(shapeAt); uint32_t kinds; if (!s) return 0; if (view || !shape_ours(r32(GX), s, kinds)) return ~0ull;
    Fifo f; shape_draw(f, s, kinds); f.end(); return 0;
}

// Its channels, lists and where its textures lie. 5: the game does all that, 2: only where they lie, 3: done
static uint32_t colours_(uint32_t m, uint32_t flags, uint32_t other) {
    const uint32_t gx = r32(GX), L = S + 4168; if (r32(gx + 1532) & ~1u) return 5;
    const int32_t light = int8_t(r8(own(other, 36, m + 28) + 1)); uint32_t on[4] = {0, 0, 0, 0}, around = 0xFFFFFFFFu;
    if (light >= 0) { if (int32_t(r32(L + 16)) != light) return 5; for (int i = 0; i < 4; i++) on[i] = r32(L + 20 + 4 * i); const int32_t a = int8_t(r8(L + 9268 + 12 * light)); if (a >= 0) around = r32(L + 8748 + 4 * a); }
    Fifo f; const uint32_t c = own(other, 28, m + 1008), n = r32(c); const bool twice = flags >> 3 & 1;
    if (n & 3) f.xf(0x100C, r32(c + 4));
    if (n & 12) f.xf(0x100A, both(around, r32(c + 8)));
    if (n & 16) f.xf(0x100E, lit(r32(c + 12), on[0], twice));
    if (n & 32) f.xf(0x1010, lit(r32(c + 16), on[1], twice));
    if (r8(S + 1) == 2) {
        const uint32_t k = r32(c + 20); if (k & 3) f.xf(0x100D, r32(c + 24)); if (k & 12) f.xf(0x100B, r32(c + 28));
        if (k & 16) f.xf(0x100F, lit(r32(c + 32), on[2], twice)); if (k & 32) f.xf(0x1011, lit(r32(c + 36), on[3], twice));
    } else { f.xf(0x100F, 0); f.xf(0x1011, 0); }
    full(f);
    const uint32_t lists = r32(m + 60) ? m + r32(m + 60) : 0, places = own(other, 32, lists + 224);
    { const uint32_t so = taken(), t = r8(S); if (t) list(f, places, t < 2 ? 32 : t < 4 ? 64 : t < 8 ? 128 : 160, so); full(f); }
    const uint32_t p = own(other, 40, m + 424); if (!lies_ours(p)) { f.end(); return 2; }
    back(f, lies_(place(f), p));
    f.end(); return 3;
}

// A material (80064A90, from 80064AC4 on). 1: only the matrices of what its indirect textures ask for are left to the game, else as colours_
uint32_t fast_material(uint32_t, uint32_t, uint32_t, uint32_t matAt, uint32_t flags, uint32_t other, uint32_t call, uint32_t stack) {
    const uint32_t m = r32(matAt); if (!m) return 0;
    const uint32_t gx = r32(GX); if (r32(gx + 1532) & ~1u || r32(gx + 1304) != REGION_OF_TEXTURE || r32(gx + 1308) != REGION_OF_PALETTE) return 0;
    const uint32_t offLists = r32(m + 60), offSteps = r32(m + 40), lists = offLists ? m + offLists : 0;
    const uint32_t steps = own(other, 12, offSteps ? m + offSteps : 0), blend = own(other, 16, lists), colours = own(other, 20, lists + 32), extra = own(other, 24, lists + 160);
    const uint32_t general = own(other, 36, m + 28), palette = own(other, 4, m + 324), images = own(other, 0, m + 64), mode = own(other, 8, m + 20), places = own(other, 40, m + 424), paint = own(other, 28, m + 1008);
    soon(images); soon(images + 128); soon(palette); soon(places); soon(places + 171); soon(paint); if (steps) soon(steps);
    Fifo f; if (stack) w32(stack + 136, general);
    fog(f, gx, int8_t(r8(general + 2)));
    { const uint32_t d = r8(general); if (!(r32(DEPTH) & 1) || r8(DEPTH + 4) != d) { w8(DEPTH + 4, d); w32(DEPTH, r32(DEPTH) | 1); const uint32_t v = (r32(gx + 556) & ~0x40u) | (d << 6 & 0x40); w32(gx + 556, v); f.bp(v); w16(gx + 2, 0); w8(LISTS, 1); } }
    palettes(f, gx, palette); textures(f, gx, images);
    {   const uint32_t is = r32(S), now = r32(mode), turn = r32(mode + 4), n = r32(S + 8); uint32_t to = n;
        if (is != now) { w32(S, now); to &= (is ^ now) >> 16 ? ~3u : ~1u; } if (r32(S + 4) != turn) { w32(S + 4, turn); to &= ~1u; } if (!(to & 4)) to = (to & ~3u) | 4; if (to != n) w32(S + 8, to); }
    if (steps && r32(STEPS) != steps) {
        w32(STEPS, steps); part(f); const uint32_t so = taken(); list(f, steps + 32, r32(STEP_SIZES + 4 * r8(steps + 12) - 4), so);
        const uint32_t a = r32(steps + 16), b = r32(steps + 20), n = r32(S + 12); if (!(n & 2) || a != r32(S + 112) || b != r32(S + 116)) { w32(S + 112, a); w32(S + 116, b); w32(S + 12, (n | 2) & ~1u); }
        sizes(f);
    }
    if (blend) { part(f); list(f, blend, 32, taken()); }
    if (colours) { part(f); list(f, colours, 128, taken()); }
    if (call) { f.end(); return 1; }
    if (extra) { part(f); const uint32_t so = taken(); if (r8(S + 3)) list(f, extra, 64, so); }
    f.end(); return colours_(m, flags, other);
}

// ---- a model's shapes one after another, in the order the model has them in (800689E0: game::LOOPS, fast_big.cpp says how these go)
namespace {
// Whether ours do all of it for this shape. m: its material, 0 when that is the one before's
bool all_ours(uint32_t gx, uint32_t m, uint32_t material, uint32_t s, uint32_t other) {
    if (r32(other + 44) | r32(other + 48) | r32(other + 52)) return false;
    if (r8(material + 32) | r8(material + 33) | r8(material + 34)) return false;                 // it is asked where a light stands
    if (!m) return true;
    if (r32(m + 52) || r32(gx + 1304) != REGION_OF_TEXTURE || r32(gx + 1308) != REGION_OF_PALETTE) return false;   // fur
    const int32_t light = int8_t(r8(own(other, 36, m + 28) + 1)); if (light >= 0 && int32_t(r32(S + 4168 + 16)) != light) return false;
    if (!lies_ours(own(other, 40, m + 424))) return false;
    return true;
}
inline uint32_t named(uint32_t model, uint32_t list_, uint32_t i) { const uint32_t d = r32(model + list_); if (!d) return 0; const uint32_t e = r32(model + d + 16 * (i + 1) + 20); return e ? model + d + e : 0; }
}
#define R(n) r[(n) - 14]
uint32_t fast_shapes(uint32_t* r, uint32_t sp) {
    static const uint8_t from[11] = {8, 12, 24, 48, 32, 36, 40, 20, 44, 28, 16}; static const uint16_t size[11] = {260, 100, 8, 512, 32, 128, 64, 40, 160, 12, 584};   // in the order of what they become
    static const uint8_t parts[5] = {0, 1, 2, 7, 10};   // of these, what is asked for ahead
    const uint32_t model = r32(R(21)), info = R(23), flags = R(24), shown = r32(info + 4), other = sp + 32, gx = r32(GX); const auto half = [](uint32_t p) { return r8(p) << 8 | r8(p + 1); };
    uint32_t nextN = 0, nextS = 0, nextM = 0, of = 0;
    for (uint32_t c = R(22);; c += 8) {
        R(22) = c; if (r8(c) == 1) return 2;
        const bool known = of == c; const uint32_t n = known ? nextN : named(model, 20, half(c + 5)); if (!n) return 1;
        const uint32_t s = known ? nextS : named(model, 56, half(c + 3)), material = known ? nextM : named(model, 48, half(c + 1));
        // the next one's parts are asked for while this one is written: each is a wait of its own otherwise
        if (r8(c + 8) != 1) {
            of = c + 8; nextN = named(model, 20, half(c + 13)); nextS = named(model, 56, half(c + 11)); nextM = named(model, 48, half(c + 9));
            if (nextN) soon(nextN + 12); if (nextS) { soon(nextS); soon(nextS + 103); } if (nextM && nextM != material) { soon(nextM); soon(nextM + 128); soon(nextM + 424); }
            if (r8(c + 16) != 1) if (const uint32_t d = r32(model + 48)) { const uint32_t e = r32(model + d + 16 * (half(c + 17) + 1) + 20); if (e) soon(model + d + e); }   // the number of the one after it, for this:
            if (nextM && nextM != material) { const uint32_t i = r32(nextM + 12); for (const int k : parts) if (const uint32_t at_ = r32(info + from[k])) { const uint32_t p = at_ + size[k] * i; soon(p); if (k == 0 || k == 10) { soon(p + 128); soon(p + size[k] - 1); } } }
        }
        if (!(shown ? r8(shown + r32(n + 12)) : r32(n + 20) >> 8 & 1)) continue;
        if (!s) return 1; if (r32(s + 52) & 2) continue;
        if (!material) return 1;
        // the material's copies that this model has of its own
        const uint32_t i = r32(material + 12), m = material != R(25) ? material : 0; for (int k = 0; k < 11; k++) { const uint32_t at_ = r32(info + from[k]); w32(other + 4 * k, at_ ? at_ + size[k] * i : 0); }
        const bool none = r32(info) & 1; w32(other + 44, none ? 0 : r32(info + 52)); w32(other + 48, none ? 0 : r32(info + 56)); w32(other + 52, none ? 0 : r32(info + 60));
        if (flags & 6 || r32(gx + 1532) & ~1u || !all_ours(gx, flags & 16 ? 0 : m, material, s, other)) return 1;
        if (m && !(flags & 16)) { w32(sp + 24, m); fast_material(0, 0, 0, sp + 24, flags, other, 0, 0); }
        uint32_t kinds; if (!shape_ours(gx, s, kinds)) { R(25) = material; return 1; }
        Fifo f; shape_lists(f, s); shape_draw(f, s, kinds); f.end(); R(25) = material;
    }
}
#undef R
