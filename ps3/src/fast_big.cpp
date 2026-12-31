// Whole functions of the game's in one go, and the loops around small ones: a scene's cameras and lights, and the matrices
// of a model's skin. The game does them with a call for every few numbers. Here every number is made by the same sums in the same order,
// and goes straight to where it belongs. tools/lift/frame.cpp holds each of them against the game's own instructions, with
// the arguments of a real match.
// Whole functions (game::BIG) answer NOT_OURS before they have written anything when there is something in it that they
// leave to the game's code. The loops (game::HOOKS) say where the game's code goes on.
#ifndef FAST_TEST
#include "estimate.h"
#include "game_image.h"
#include "ps3_runtime.h"
#include <cmath>
#include <cstdint>
#endif

uint32_t fast_concat(uint32_t, uint32_t, uint32_t), fast_inverse(uint32_t, uint32_t, uint32_t), fast_normals(uint32_t, uint32_t, uint32_t), fast_concats(uint32_t, uint32_t, uint32_t, uint32_t);
constexpr uint64_t NOT_OURS = ~0ull;
namespace big_ones {
#ifndef FAST_TEST
using W4 = uint32_t __attribute__((may_alias, aligned(1))); using W2 = uint16_t __attribute__((may_alias, aligned(1)));
inline uint32_t r32(uint32_t a) { return *reinterpret_cast<const W4*>(uintptr_t(a)); }
inline uint32_t r16(uint32_t a) { return *reinterpret_cast<const W2*>(uintptr_t(a)); }
inline uint32_t r8(uint32_t a) { return *ram(a); }
inline void w32(uint32_t a, uint32_t v) { *reinterpret_cast<W4*>(uintptr_t(a)) = v; }
inline void w16(uint32_t a, uint32_t v) { *reinterpret_cast<W2*>(uintptr_t(a)) = uint16_t(v); }
inline void w8(uint32_t a, uint32_t v) { *ram(a) = uint8_t(v); }
inline void soon(uint32_t a) { __builtin_prefetch(reinterpret_cast<const void*>(uintptr_t(a))); }
struct Fifo {
    uint8_t* p; Fifo() : p(reinterpret_cast<uint8_t*>(uintptr_t(at(FIFO)))) {}
    void end() { at(FIFO) = uint32_t(uintptr_t(p)); }
    void b(uint32_t v) { *p++ = uint8_t(v); }
    void w(uint32_t v) { *reinterpret_cast<W4*>(p) = v; p += 4; }
};
inline double root(double x) { return __builtin_sqrt(x); }
#endif
inline float f(uint32_t a) { return at<float>(a); }
inline void f(uint32_t a, float v) { at<float>(a) = v; }
inline float sum(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
inline float minus(float a, float b, float c) { return __builtin_fmaf(a, b, -c); }
inline float less(float a, float b, float c) { return -__builtin_fmaf(a, b, -c); }
// Eight bytes at a time, as they are
inline void copy(uint32_t from, uint32_t to, int eights) { for (int i = 0; i < eights; i += 2, from += 16, to += 16) { const double a = at<double>(from), b = at<double>(from + 8); at<double>(to) = a; at<double>(to + 8) = b; } }

constexpr uint32_t CAMERAS = game::CAMERAS;   // what the game keeps of the scene's 32 for drawing: +2 which one is in use, +52 the view
}

// ---- the lights as the graphics chip needs them: taken over from the scene's, turned to the view, and the first eight sent
uint64_t fast_light_set(uint32_t s, uint32_t from, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    using namespace big_ones; const uint32_t many = r16(from), mine = r16(s), lights = r32(s + 4);
    if (mine >= many && r16(s + 2) >= r16(from + 2)) {
        uint32_t a = r32(from + 4), b = lights, c = r32(from + 8), e = r32(s + 8);
        for (uint32_t i = 0; i < many; i++, a += 68, b += 68, c += 4, e += 4) {
            const uint32_t w = r32(a); if (!(w & 4)) w32(b, r32(b) & ~4u); else if (a != b) { w32(b, w); copy(a + 4, b + 4, 8); }
            w32(e, r32(c));
        }
        c = r32(from + 12); e = r32(s + 12); for (uint32_t i = 0; i < r16(from + 2); i++, c += 12, e += 12) { const uint32_t x = r32(c), y = r32(c + 4), z = r32(c + 8); w32(e, x); w32(e + 4, y); w32(e + 8, z); }
    }
    const uint32_t v = CAMERAS + 52 + 48 * r16(CAMERAS + 2); const float m0 = f(v), m1 = f(v + 4), m2 = f(v + 8), m3 = f(v + 12), m4 = f(v + 16), m5 = f(v + 20), m6 = f(v + 24), m7 = f(v + 28), m8 = f(v + 32), m9 = f(v + 36), m10 = f(v + 40), m11 = f(v + 44);
    const uint32_t both = many < mine ? many : mine; const float one = f(game::ONE), none = f(game::NONE), far = f(game::FAR);
    for (uint32_t i = 0, l = lights; i < both; i++, l += 68) {
        const uint32_t w = r32(l), o = l + 4; if (!(w & 4)) continue;
        const float x = -f(o + 52), y = -f(o + 56), z = -f(o + 60), a = (m0 * x + m1 * y) + m2 * z, b = (m4 * x + m5 * y) + m6 * z, c = (m8 * x + m9 * y) + m10 * z;
        if (w & 8) {
            const float p = -a, q = -b, r = one + -c; float n = r * r + (p * p + q * q); if (none != n) n = float(root(n)); n = one / n;
            f(o + 52, p * n); f(o + 56, q * n); f(o + 60, r * n); f(o + 40, far * a); f(o + 44, far * b); f(o + 48, far * c);
        } else {
            const float p = f(o + 40), q = f(o + 44), r = f(o + 48);
            f(o + 40, sum(m2, r, m0 * p) + (m3 + m1 * q)); f(o + 44, sum(m6, r, m4 * p) + (m7 + m5 * q)); f(o + 48, sum(m10, r, m8 * p) + (m11 + m9 * q)); f(o + 52, -a); f(o + 56, -b); f(o + 60, -c);
        }
    }
    w32(s + 16, ~0u); for (int n = 20; n < 36; n += 4) w32(s + n, 0); w32(s + 36, ~0u); w32(s + 40, ~0u);
    Fifo to; uint32_t n = 0;
    for (uint32_t i = 0, l = lights; n < 8 && i < mine; i++, l += 68) if (r32(l) & 4) {
        w8(s + 36 + n, i); to.b(0x10); to.w(0xF0600u + 16 * n); for (int k = 0; k < 3; k++) to.w(0); for (int k = 12; k < 64; k += 4) to.w(r32(l + 4 + k)); n++;
    }
    to.end(); if (n) w16(r32(game::GX_STATE) + 2, 1); return 0;
}

// ---- a model's matrices for drawing: the view times each of them, and what turns its directions
namespace big_ones {
// A node of the model by its number, 0 when it has none
inline uint32_t node(uint32_t model, uint32_t i) { const uint32_t o = r32(model + 20); if (!o) return 0; const uint32_t d = model + o, e = r32(d + 16 * (i + 1) + 20); return e ? d + e : 0; }
inline void turn_only(uint32_t from, uint32_t to) { for (int i = 0; i < 3; i++, from += 16, to += 12) { const uint32_t a = r32(from), b = r32(from + 4), c = r32(from + 8); w32(to, a); w32(to + 4, b); w32(to + 8, c); } }
// The matrix for directions, three rows of three, with the guess bettered twice
inline void directions(uint32_t m, uint32_t to) {
    const float a = f(m), b = f(m + 4), c = f(m + 8), d = f(m + 16), e = f(m + 20), g = f(m + 24), h = f(m + 32), i = f(m + 36), j = f(m + 40);
    float o00 = minus(e, j, i * g), o01 = minus(g, h, j * d), o10 = minus(i, c, b * j), o11 = minus(j, a, c * h), o20 = minus(b, g, e * c), o21 = minus(c, d, g * a), o02 = minus(d, i, e * h), o12 = minus(b, h, a * i), o22 = minus(a, e, b * d);
    const float det = sum(h, o20, sum(d, o10, a * o00)); if (det == 0.0f) return;
    float r = float(estimate_res(det)); r = less(det, r * r, r + r); r = less(det, r * r, r + r);
    f(to, o00 * r); f(to + 4, o01 * r); f(to + 8, o02 * r); f(to + 12, o10 * r); f(to + 16, o11 * r); f(to + 20, o12 * r); f(to + 24, o20 * r); f(to + 28, o21 * r); f(to + 32, o22 * r);
}
}
uint64_t fast_skin(uint32_t to, uint32_t turns, uint32_t from, uint32_t flags, uint32_t many, uint32_t view, uint32_t model_at, uint32_t normals, uint32_t) {
    using namespace big_ones; if (!many) return 0;
    for (uint32_t i = 0; i < many; i++) if (r32(flags + 4 * i) & 255) return NOT_OURS;     // turned to the camera: the game's own
    const uint32_t model = r32(model_at), nodes = model + game::MODEL + r32(model + game::MODEL + 36) + 4, W = game::BLEND_WORK;
    if (many > 1) fast_concats(view, from, to, many); else fast_concat(view, from, to);
    for (uint32_t i = 0; i < many; i++) {
        const uint32_t id = r32(nodes + 4 * i), out = to + 48 * i; if (!(id >> 31)) if (const uint32_t n = node(model, id); n && r32(n + 20) & 0x400) { const uint32_t up = node(model, r32(n + 28)); fast_concat(W + 48 * (up ? r32(up + 16) : 0), from + 48 * i, out); }
        if (!turns) continue;
        const uint32_t t = turns + 36 * i, s = normals + 48 * i;
        if (r32(flags + 4 * i) & 0x20000000u) { if (normals) { copy(out, s, 6); w32(s + 12, 0); w32(s + 28, 0); w32(s + 44, 0); } turn_only(out, t); }
        else if (normals) { fast_normals(out, s, 0); turn_only(s, t); } else directions(out, t);
    }
    return 0;
}

// ---- what an animation says about one bone at one moment: its size, its angles and its place
float fast_key4(uint32_t, float), fast_key6(uint32_t, float); uint32_t fast_angles(uint32_t, float, float, float);
namespace big_ones {
// The moment, also as the bits it lies in memory with: they rise with it, and whole numbers are compared without waiting
struct Moment { float t; int32_t bits; };
// Between two keys of twelve bytes: the time, the number, the slope
float key12(uint32_t data, const Moment& m) {
    const uint32_t n = r16(data), first = data + 8, last = first + 12 * (n - 1);
    if (m.t <= f(first)) return f(first + 4);
    if (f(last) <= m.t) return f(last + 4);
    uint32_t k = first; const int32_t lowest = int32_t(r32(first));
    if (lowest >= 0) { for (uint32_t left = n; left > 1;) { const uint32_t half = left >> 1; k += (half * 12) & ~uint32_t((m.bits - int32_t(r32(k + 12 * half))) >> 31); left -= half; } }
    else while (f(k + 12) <= m.t) k += 12;
    const float t0 = f(k), v0 = f(k + 4); if (m.t == t0) return v0;
    const float since = m.t - t0, long_ = f(k + 12) - t0, fall = v0 - f(k + 16); float r = float(estimate_res(long_)); r = less(long_, r * r, r + r);
    const float s = since * r, back = minus(since, r, 1.0f), a = minus(2.0f, s, 3.0f) * fall, b = sum(back, f(k + 8), s * f(k + 20));
    return sum(since * back, b, sum(s, s * a, v0));
}
// Three numbers, each one a constant or a curve. kind: 0 constants, 1 to 3 keys of 4, 6 and 12 bytes
struct Three { float x, y, z; };
inline float number(uint32_t at_, bool constant, int kind, uint32_t data, const Moment& m) {
    if (constant) return f(at_); const uint32_t c = data + r32(at_); return kind == 1 ? fast_key4(c, m.t) : kind == 2 ? fast_key6(c, m.t) : key12(c, m);
}
inline Three three(uint32_t at_, uint32_t constants, int kind, uint32_t data, const Moment& m) {
    if (!kind) return {f(at_), f(at_ + 4), f(at_ + 8)};
    return {number(at_, constants & 1, kind, data, m), number(at_ + 4, constants & 2, kind, data, m), number(at_ + 8, constants & 4, kind, data, m)};
}
// Every moment has its own number, of a byte, two or four
float each_moment(uint32_t c, int size, uint32_t last, const Moment& m) {
    const uint32_t at_ = size == 4 ? c : c + 8; const float by = size == 4 ? 0 : f(c), from = size == 4 ? 0 : f(c + 4);
    const auto one = [&](uint32_t i) { return size == 4 ? f(at_ + 4 * i) : sum(by, float(size == 1 ? r8(at_ + i) : r16(at_ + 2 * i)), from); };
    if (m.t <= 0.0f) return one(0);
    const int e = (m.bits >> 23) - 127; const uint32_t i = e < 0 ? 0 : e > 15 ? 65535 : ((m.bits & 0x7FFFFF) | 0x800000) >> (23 - e);
    if (last <= i) return one(last);
    const float v = one(i), part = m.t - float(i); if (part == 0.0f) return v;
    return sum(part, one((i + 1) & 65535) - v, v);
}
void one_bone(uint32_t info, uint32_t data, uint32_t to, const Moment& m) {
    const uint32_t w = r32(data + 4), what = w >> 22 & 7; uint32_t p = data + 8, out = w & 0x1FFF;
    if (what & 1) {
        const int kind = w >> 25 & 3; Three s;
        if (w & 16) { const float x = number(p, !kind || w & 0x2000, kind, data, m); s = {x, x, x}; p += 4; } else { s = three(p, w >> 13, kind, data, m); p += 12; }
        f(to + 4, s.x); f(to + 8, s.y); f(to + 12, s.z);
    } else { w32(to + 4, 0x3F800000u); w32(to + 8, 0x3F800000u); w32(to + 12, 0x3F800000u); }
    if (what & 2) {
        const int kind = w >> 27 & 7; Three a = {0, 0, 0};
        if (kind < 4) a = three(p, w >> 16, kind, data, m);
        else if (kind < 7) { const uint32_t last = r16(info); const int size = 1 << (kind - 4); const auto one = [&](uint32_t at_, uint32_t constant) { return constant ? f(at_) : each_moment(data + r32(at_), size, last, m); }; a = {one(p, w & 0x10000), one(p + 4, w & 0x20000), one(p + 8, w & 0x40000)}; }
        if (kind < 7) p += 12;
        const float by = f(game::DEGREES); fast_angles(to + 28, by * a.x, by * a.y, by * a.z); f(to + 16, a.x); f(to + 20, a.y); f(to + 24, a.z); out |= 0x80000000u;
        if (!(what & 4)) { w32(to + 40, 0); w32(to + 56, 0); w32(to + 72, 0); }
    } else for (int n = 0; n < 12; n++) w32(to + 28 + 4 * n, n % 5 ? 0 : 0x3F800000u);
    if (what & 4) { const Three s = three(p, w >> 19, w >> 30, data, m); f(to + 40, s.x); f(to + 56, s.y); f(to + 72, s.z); }
    w32(to, out);
}
constexpr uint32_t OF_ONE = game::OF_ONE;    // what an animation that is not mixed answers with
inline uint32_t bone_of(uint32_t animation, uint32_t to, uint32_t i) {
    const uint32_t k = r16(r32(animation + 20) + 2 * i); if (k & 0xC000) { w32(to, 0); return to; }
    if (const uint32_t ready = r32(animation + 48)) return ready + 76 * k;
    const uint32_t file = r32(animation + 44), d = file + r32(file + 16); one_bone(file + 32, d + r32(d + 16 * (k + 1) + 20), to, {f(animation + 24), int32_t(r32(animation + 24))}); return to;
}
}
uint64_t fast_bone_of(uint32_t animation, uint32_t to, uint32_t i, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return big_ones::bone_of(animation, to, i); }
// The same where up to a few animations are mixed; mostly only one of them has a say
uint64_t fast_mixed_bone(uint32_t mix, uint32_t to, uint32_t i, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
    using namespace big_ones; const int32_t many = int32_t(r32(mix + 24)); const uint32_t all = r32(mix + 28), shares = r32(mix + 32); uint32_t only = 0;
    for (int32_t n = 0; n < many; n++) { const uint32_t a = r32(all + 4 * n); if (!a || !(r32(shares + 4 * n) << 1) || r16(r32(a + 20) + 2 * i) & 0xC000) continue; if (only) return NOT_OURS; only = a; }
    if (!only) { w32(to, 0); return to; }
    if (r32(r32(only) + 56) != OF_ONE) return NOT_OURS;
    return bone_of(only, to, i);
}

// ---- a bone's matrix from the one it hangs on, with the sizes of both
namespace big_ones {
inline void sized(uint32_t to, uint32_t m, uint32_t s) { const float x = f(s), y = f(s + 4), z = f(s + 8); for (int i = 0; i < 3; i++, m += 16, to += 16) { const float a = f(m), b = f(m + 4), c = f(m + 8); const uint32_t d = r32(m + 12); f(to, a * x); f(to + 4, b * y); f(to + 8, c * z); w32(to + 12, d); } }
}
uint64_t fast_bone(uint32_t to, uint32_t size, uint32_t up, uint32_t up_size, uint32_t flags, uint32_t what, uint32_t, uint32_t, uint32_t stack) {
    using namespace big_ones; const uint32_t w = r32(what); const bool plain = flags & 0x40000000u;
    if (w & 6) { if (plain) copy(up, to, 6); else sized(to, up, up_size); }
    else if (w & 0x20) {
        if (plain) { const float x = f(what + 40), y = f(what + 56), z = f(what + 72); for (int i = 0; i < 3; i++) { const uint32_t m = up + 16 * i, o = to + 16 * i; const float t = sum(f(m + 8), z, f(m) * x) + (f(m + 12) + f(m + 4) * y); copy(m, o, 2); f(o + 12, t); } }
        else { const uint32_t t = (stack - 64) & ~15u; for (int i = 0; i < 3; i++) { const float s = f(up_size + 4 * i); for (int k = 0; k < 16; k += 4) f(t + 16 * i + k, f(what + 28 + 16 * i + k) * s); } fast_concat(up, t, to); }
    }
    else if (plain) fast_concat(up, what + 28, to);
    else { sized(to, up, up_size); fast_concat(to, what + 28, to); }
    if (w & 8) { const uint32_t one = r32(game::ONE); w32(size, one); w32(size + 4, one); w32(size + 8, one); flags |= 0x40000000u; }
    else { const uint32_t x = r32(what + 4), y = r32(what + 8), z = r32(what + 12); w32(size, x); w32(size + 4, y); w32(size + 8, z); flags &= 0x3FFFFFFFu; }
    return w & 0x10 ? flags | 0x10000000u : flags & 0x0FFFFFFFu;
}

// ---- Loops (game::LOOPS). They get the game's r14 to r31 to read and to change, and its stack, do as many turns as they can,
// and say where the game goes on: at the turn that they leave to it, or behind the loop.
namespace big_ones {
// What a bone stands like when no animation speaks of it
void at_rest(uint32_t n, uint32_t to) {
    const uint32_t k = r32(n + 20); uint32_t w = 0;
    if (k & 8) { w = 24; const uint32_t one = r32(game::ONE); w32(to + 4, one); w32(to + 8, one); w32(to + 12, one); }
    else { if (k & 16) w = 16; const uint32_t x = r32(n + 32), y = r32(n + 36), z = r32(n + 40); w32(to + 4, x); w32(to + 8, y); w32(to + 12, z); }
    if (k & 4) { for (int i = 0; i < 12; i++) w32(to + 28 + 4 * i, i % 5 ? 0 : 0x3F800000u); w |= 32; }
    else { const float x = f(n + 44), y = f(n + 48), z = f(n + 52), by = f(game::DEGREES); fast_angles(to + 28, by * x, by * y, by * z); f(to + 16, x); f(to + 20, y); f(to + 24, z); }
    if (k & 2) w |= 64; else { const uint32_t x = r32(n + 56), y = r32(n + 60), z = r32(n + 64); w32(to + 40, x); w32(to + 56, y); w32(to + 72, z); }
    if ((w & 96) == 96) w |= w & 8 ? 6 : 4;
    w32(to, w | 0x80000001u | (k & 0x20 ? 0x400 : 0) | (k & 0x40 ? 0x800 : 0));
}
inline uint32_t half(uint32_t a) { return r8(a) << 8 | r8(a + 1); }
// A model's bones, from its list of what hangs on what. `wanted`: a byte for each says whether it is still to be done
struct Bones { uint32_t model, animation, listener, matrices, flags, sizes, list, wanted, to, plain, own, marks, sp; };
// 0: the game has to do this one, 1: done, 2: done, and it was the last that was wanted
int bone_step(const Bones& b, uint32_t cmd, uint32_t& off) {
    const uint32_t kind = r8(cmd), i = half(cmd + 1), up = half(cmd + 3);
    if (kind != 2) {
        w32(b.list + off, i); off += 4; w32(b.flags + 4 * i, r32(b.flags + 4 * up)); copy(b.matrices + 48 * up, b.matrices + 48 * i, 6);
        const uint32_t from = b.sizes + 12 * up, to = b.sizes + 12 * i; for (int k = 0; k < 12; k += 4) w32(to + k, r32(from + k)); return 1;
    }
    const bool heard = b.listener && r16(b.listener + 6) == i && r8(b.listener + 4) & 3; if (heard) return 0;
    const int wanted = b.wanted ? int8_t(r8(b.wanted + i)) : 3; if (wanted < 2) return 1;
    if (b.plain || (i && b.own)) return 0;
    const uint32_t m = r32(b.model), names = r32(m + 20); if (!names) return 0; const uint32_t at_ = r32(m + names + 16 * (i + 1) + 20); if (!at_) return 0; const uint32_t n = m + names + at_;
    uint32_t is = 0; if (b.animation) {
        const uint32_t who = r32(r32(b.animation) + 56), id = r32(n + 12); uint64_t r = NOT_OURS;
        if (who == game::OF_MIX) r = fast_mixed_bone(b.animation, b.to, id, 0, 0, 0, 0, 0, 0); else if (who == OF_ONE) r = bone_of(b.animation, b.to, id);
        if (r == NOT_OURS) return 0; is = uint32_t(r);
    }
    if (!is || !r32(is)) { at_rest(n, b.to); is = b.to; }
    if (r32(is) & 0x400) return 0;
    const uint32_t k = r32(n + 16); uint32_t mine = i, its = up; if (!b.wanted) mine = k; else { const uint32_t over = r32(n + 92); its = over ? r32(n + over + 12) : 0; }
    w32(b.list + off, k); off += 4;
    const uint32_t mark = r32(n + 24), w = uint32_t(fast_bone(b.matrices + 48 * k, b.sizes + 12 * mine, b.matrices + 48 * up, b.sizes + 12 * its, r32(b.flags + 4 * up), is, 0, 0, b.sp));
    w32(b.flags + 4 * k, (w & ~0xFFu) | mark); if (b.wanted) { if (mark) w32(b.marks, r32(b.marks) | 2); w8(b.wanted + i, 1); }
    return wanted == 2 ? 2 : 1;
}
}
#define R(n) r[(n) - 14]
// All bones of a model (80067900)
uint32_t fast_all_bones(uint32_t* r, uint32_t sp) {
    using namespace big_ones; const Bones b = {R(21), R(14), R(22), R(18), R(19), R(16), R(30), 0, sp + 36, r8(sp + 112), r32(sp + 116), 0, sp};
    for (uint32_t c = R(20);; c += 5) { if (r8(c) == 1) { R(20) = c; return 2; } if (!bone_step(b, c, R(17))) { R(20) = c; return 1; } R(29)++; }
}
#undef R
