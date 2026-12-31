// fast <disc folder> [runs] [which]: the small functions of ours (ps3/src/fast.cpp) against the game's own instructions, on the
// same memory: what they give back and every byte they leave must agree.
#define main sim_main
#include "sim.cpp"
#undef main
static vector<uint8_t> M(0x400000);     // 0x80C00000 to 0x81000000
static vector<uint8_t> G;                // the game's own memory from 0x80200000 to 0x80400000, as its file has it
static uint8_t* ram(u32 a) { if (a >= 0x80200000u && a < 0x80400000u && !G.empty()) return &G[a - 0x80200000u]; if (a < 0x80C00000u || a >= 0x81000000u) { printf("outside: %08X\n", a); exit(1); } return &M[a - 0x80C00000u]; }
#define FAST_TEST
typedef u32 VU __attribute__((vector_size(16))); typedef int32_t VI __attribute__((vector_size(16))); typedef float VF __attribute__((vector_size(16)));
#define vector_unsigned_int VU
static void vec_st(VU v, int o, u32* p) { memcpy((char*)p + o, &v, 16); } static void vec_st(VF v, int o, float* p) { memcpy((char*)p + o, &v, 16); } static void vec_st(VI v, int o, int32_t* p) { memcpy((char*)p + o, &v, 16); }
static VI vec_ld(int o, const int32_t* p) { VI v; memcpy(&v, (const char*)p + o, 16); return v; } static VF vec_ld(int o, const float* p) { VF v; memcpy(&v, (const char*)p + o, 16); return v; }
static VF vec_ctf(VI v, int) { VF r; for (int i = 0; i < 4; i++) r[i] = float(v[i]); return r; }
static VI vec_cts(VF v, int) { VI r; for (int i = 0; i < 4; i++) r[i] = v[i] != v[i] ? 0 : v[i] >= 2147483648.0f ? 0x7FFFFFFF : v[i] <= -2147483648.0f ? int(0x80000000) : int(v[i]); return r; }
#define FAST_VEC
#include "../../out/lift/fast_host.inc"
namespace second {   // the ones with matrices see memory in a PS3's order of bytes
#include "vmx_host.h"
struct Words { uint8_t b[16]; Words(u32 a, u32 b_, u32 c, u32 d) { u32 v[4] = {a, b_, c, d}; for (int i = 0; i < 4; i++) big<u32>(b + 4 * i, v[i]); } operator const u32*() const { return reinterpret_cast<const u32*>(b); } };
#include "../../out/lift/fast_math_host.inc"
}
u32 fast_concat(u32 a, u32 b, u32 c) { return second::fast_concat(a, b, c); } u32 fast_inverse(u32 a, u32 b, u32 c) { return second::fast_inverse(a, b, c); }
u32 fast_echo(u32 a, u32 b) { return second::fast_echo(a, b); } u32 fast_blend(u32 a, u32 b, u32 c, u32 d) { return second::fast_blend(a, b, c, d); } u32 fast_angles(u32 a, float x, float y, float z) { return second::fast_angles(a, x, y, z); }
float fast_key4(u32 a, float t) { return second::fast_key4(a, t); } float fast_key6(u32 a, float t) { return second::fast_key6(a, t); }
u32 fast_turn(u32 a, u32 b, u32 c) { return second::fast_turn(a, b, c); } u32 fast_normals(u32 a, u32 b, u32 c) { return second::fast_normals(a, b, c); } u32 fast_project(u32 a, u32 b, u32 c) { return second::fast_project(a, b, c); } u32 fast_concats(u32 a, u32 b, u32 c, u32 d) { return second::fast_concats(a, b, c, d); }


static u32 o32(u32 a) { return __builtin_bswap32(*(u32*)ram(a)); }
// The echo, blended bones, three angles and the keys of an animation: made-up ones, through the game's own instructions and ours
static int more_test(Lift& L, int runs) {
    static vector<u32> none; int bad = 0; const u32 B = 0x80C00000u; double worst = 0;
    for (int f : {14, 15, 16, 17, 13}) { long long steps = 0; for (int n = 0; n < (f == 13 ? runs / 8 + 2 : runs); n++) {
        u64 q = mix(n * 7919 + f); auto rnd = [&](u32 m) { q = mix(q); return u32(q >> 8) % m; };
        fill(M.begin(), M.end(), 0); G.assign(&L.mem[0x200000], &L.mem[0x400000]);
        auto w32 = [&](u32 a, u32 v) { v = __builtin_bswap32(v); memcpy(ram(a), &v, 4); }; auto num = [&](u32 a, float x) { u32 v; memcpy(&v, &x, 4); w32(a, v); }; auto w16 = [&](u32 a, u32 v) { *ram(a) = v >> 8; *ram(a + 1) = v; };
        auto some = [&] { return float(int(rnd(2000000)) - 1000000) * (rnd(3) ? 1e-6f : 1e-3f); }; u32 a = 0, b = 0, c = 0, d = 0; float x = 0, y = 0, z = 0;
        if (f == 13) { a = B + 0x100; b = B + 0x200; u32 to = B + 0x1000; auto line = [&](u32 size, int kind) { const u32 at = to; for (u32 i = 0; i < size; i++) if (kind) w32(at + 4 * i, rnd(60000) - 30000); else num(at + 4 * i, some() * 100); to += 4 * size + 32 * rnd(3); return at; };
            for (int i = 0; i < 3; i++) w32(a + 4 * i, line(96, 1));
            auto idx = [&](u32 at, u32 size) { w32(b + at, rnd(size)); }; auto size_ = [&] { return n % 7 == 5 ? 1 + rnd(20) : 17 + rnd(500); }; const u32 nt = size_(), nb = rnd(2) ? size_() : 0;
            w32(b + 16, nt); idx(12, nt); w32(b + 44, nb); if (nb) idx(40, nb); for (int k = 0; k < 3; k++) { w32(b + 4 * k, line(nt, 0)); if (nb) w32(b + 28 + 4 * k, line(nb, 0)); num(b + 160 + 4 * k, some()); }
            for (int k = 0; k < 2; k++) { const u32 c = size_(), p = size_(); w32(b + 84 + 4 * k, c); idx(76 + 4 * k, c); w32(b + 140 + 4 * k, p); idx(132 + 4 * k, p); num(b + 100 + 4 * k, 0.9f * some()); for (int s = 0; s < 3; s++) { w32(b + 52 + 8 * s + 4 * k, line(c, 0)); w32(b + 108 + 8 * s + 4 * k, line(p, 0)); } }
            for (int o : {24, 156, 172, 208, 212, 224, 228}) num(b + o, rnd(1000) * 0.001f); if (n % 9 == 8) w32(b + 176, 1 + rnd(3));
            for (int o : {216, 220}) if (rnd(2)) { const u32 l = B + 0x400 + 4 * (o - 216); w32(b + o, l); for (int i = 0; i < 3; i++) w32(l + 4 * i, line(96, 1)); } }
        if (f == 14) { a = B + 0x4000; b = B + 0x1000; c = B + 0x100; d = B + 0x8000; const u32 m = B + 0x10000, dict = 0x40; w32(c, m); w32(m + 20, dict); for (u32 i = 0; i < 8; i++) { w32(m + dict + 20 + 16 * (i + 1), 0x200 + i * 0x100); for (int k = 0; k < 12; k++) num(m + dict + 0x200 + i * 0x100 + 160 + 4 * k, some()); }
            for (u32 i = 0; i < 60; i++) { w32(b + 4 * i, rnd(16) << 28 | rnd(256)); for (int k = 0; k < 12; k++) { num(a + 48 * i + 4 * k, some()); num(game::BLEND_WORK + 48 * i + 4 * k, some()); } }
            u32 p = d; for (int k = 1 + rnd(12); k; k--) { if (rnd(2)) { *ram(p) = 2; w16(p + 1, rnd(60)); w16(p + 3, rnd(8)); p += 5; } else { const u32 many = rnd(9); *ram(p) = 3; w16(p + 1, rnd(60)); *ram(p + 3) = many; p += 4; for (u32 j = 0; j < many; j++, p += 6) { w16(p, rnd(60)); float v = rnd(1000) * 0.001f; u32 bits_; memcpy(&bits_, &v, 4); w16(p + 2, bits_ >> 16); w16(p + 4, bits_); } } } *ram(p) = 1; }
        if (f == 15) { a = B + 0x100; auto angle = [&] { const int k = rnd(12); return k == 0 ? 0.0f : k == 1 ? 65536.0f : k == 2 ? -65536.0f : k == 3 ? float(rnd(300000)) : k == 4 ? float(rnd(256)) : some() * 500; }; x = angle(); y = angle(); z = angle(); }
        if (f == 16 || f == 17) { a = B + 0x100; const u32 size = f == 16 ? 4 : 6; u32 count = 2 + rnd(rnd(3) ? 10 : 60); int t = rnd(rnd(2) ? 3 : 20) * (f == 16 ? 1 : 32); vector<int> ts; for (u32 i = 0; i < count && t < (f == 16 ? 256 : 32000); i++) { ts.push_back(t); t += f == 16 ? 1 + rnd(9) : 1 + rnd(400); } count = ts.size(); w16(a, count);
            if (count < 2) continue; const float unit = f == 16 ? 1 : 32; num(a + 4, 1.0f / ((ts.back() - ts[0]) / unit)); num(a + 8, some()); num(a + 12, some());
            for (u32 i = 0; i < count; i++) if (f == 16) w32(a + 16 + size * i, u32(ts[i]) << 24 | rnd(4096) << 12 | rnd(4096)); else { w16(a + 16 + size * i, ts[i]); w16(a + 18 + size * i, rnd(65536)); w16(a + 20 + size * i, rnd(65536)); }
            const int k = rnd(8); x = k == 0 ? ts[rnd(count)] / unit : k == 1 ? -1.0f * rnd(4) : k == 2 ? ts.back() / unit + rnd(9) : k == 3 ? ts[0] / unit - 0.25f : ts[0] / unit + (ts.back() - ts[0]) / unit * (rnd(100000) / 100000.0f); }
        static Run* r; delete r; r = new Run(L, none, 1); Run& R = *r; for (u32 i = 0; i < 0x40000; i++) R.gm.w[B + i] = M[i]; for (u32 i = 0x80200000u; i < 0x80400000u; i++) if (f == 14 ? i >= game::BLEND_WORK && i < game::BLEND_WORK + 4096 : f == 15 && i >= game::SINES && i < game::SINES + 4096) R.gm.w[i] = G[i - 0x80200000u];
        for (u32 i = 0x80381680u; i < 0x80381690u; i++) R.gm.w[i] = L.mem[i - game::MEM1];
        for (int o = -31800; o < -25000; o += 4) for (int k = 0; k < 4; k++) R.gm.w[game::SDA2 + o + k] = L.mem[game::SDA2 + o + k - game::MEM1];
        for (int i = 0; i < 32; i++) { R.g.r[i] = 0x1000 + i; R.g.f[i] = R.g.p[i] = i; } R.g.cr = 0; R.g.ca = 0; R.g.ctr = 0; R.g.gk = 0xFF; const u32 kinds[8] = {0, 0, 0x40004, 0x50005, 0x60006, 0x70007, 0x5070507, 0x8070807}; for (int i = 0; i < 8; i++) R.g.gq[i] = kinds[i];
        R.g.r[1] = 0x80CF0000u; R.g.r[2] = game::SDA2; R.g.r[13] = game::SDA; R.g.lr = 0x80000100u; R.g.r[3] = a; R.g.r[4] = b; R.g.r[5] = c; R.g.r[6] = d; R.g.f[1] = R.g.p[1] = x; R.g.f[2] = R.g.p[2] = y; R.g.f[3] = R.g.p[3] = z;
        u32 pc = game::FAST[f]; try { while (pc != 0x80000100u) { pc = R.guest(pc); R.gw.clear(); steps++; } } catch (Bad& e) { printf("%d: %s at %08X\n", f, e.s.c_str(), pc); return 1; }
        float mine = 0; if (f == 13) fast_echo(a, b); if (f == 14) fast_blend(a, b, c, d); if (f == 15) fast_angles(a, x, y, z); if (f == 16) mine = fast_key4(a, x); if (f == 17) mine = fast_key6(a, x);
        if ((f == 16 || f == 17) && mine != float(R.g.f[1])) { worst = max(worst, fabs(mine - R.g.f[1])); if (bad++ < 12) printf("function %d run %d at %g: %.9g, the game's %.9g\n", f, n, x, mine, R.g.f[1]); }
        for (u32 i = 0; i < 0x40000; i += 4) { u32 u = 0; for (int k = 0; k < 4; k++) u = u << 8 | R.gm.w[B + i + k]; const u32 o = o32(B + i); if (u != o && ((u | o) & 0x7FFFFFFFu)) { if (bad++ < 12) printf("function %d run %d: at %x %08X, the game's %08X\n", f, n, i, o, u); break; } }
        if (f == 14) for (u32 i = game::BLEND_WORK; i < game::BLEND_WORK + 4096; i += 4) { u32 u = 0; for (int k = 0; k < 4; k++) u = u << 8 | R.gm.w[i + k]; const u32 o = o32(i); if (u != o && ((u | o) & 0x7FFFFFFFu)) { if (bad++ < 12) printf("function %d run %d: work at %x %08X, the game's %08X\n", f, n, i, o, u); break; } }
    } printf("function %d: %lld instructions of the game's\n", f, steps); }
    G.clear(); printf("this game's own: %d runs differ\n", bad); return bad != 0;
}

int main(int c, char** v) {
    static Lift L; if (!L.load(v[1])) return 1; L.run(); static vector<u32> none;
    if (c > 3 && atoi(v[3]) == 98) return more_test(L, atoi(v[2]));
    if (c > 3 && atoi(v[3]) == 90) {     // the square root against the instruction
        int bad = 0, n = atoi(v[2]) * 20; for (int k = 0; k < n; k++) {
            u64 q = mix(k * 31 + 7); double x = k == 0 ? 0 : k == 1 ? -0.0 : k == 2 ? 1 : k == 3 ? INFINITY : k == 4 ? NAN : k % 5 == 0 ? double(float(q % 100000) / 7) : k % 5 == 1 ? dbl(q >> 1) : k % 5 == 2 ? dbl(q >> 14) : dbl((q >> 12) | u64(1000 + q % 47) << 52);
            Run R(L, none, k); for (int i = 0; i < 32; i++) { R.g.r[i] = i; R.g.f[i] = R.g.p[i] = i; } R.g.cr = 0; R.g.ca = 0; R.g.gk = 0; R.g.r[1] = 0x80CF0000u; R.g.r[2] = game::SDA2; R.g.r[13] = game::SDA; R.g.lr = 0x80000100u; R.g.f[1] = x;
            u32 pc = game::ROOT; for (int i = 0; pc != 0x80000100u && i < 9000; i++) { pc = R.guest(pc); R.gw.clear(); }
            if (bits(nan1(R.g.f[1])) != bits(nan1(sqrt(x))) && bad++ < 9) printf("root of %.17g: %.17g, the game's %.17g\n", x, sqrt(x), R.g.f[1]);
        } printf("root: %d of %d differ\n", bad, n); return bad != 0;
    } const int runs = c > 2 ? atoi(v[2]) : 400; int bad = 0; long long total = 0;
    const int only = c > 3 ? atoi(v[3]) : -1;
    for (int f = 0; f < 13; f++) if ((f < 3 || f > 6) && game::FAST[f]) if (only < 0 || f == only) for (int n = 0; n < runs; n++) {
        u64 q = mix(n * 7919 + f); auto rnd = [&](u32 m) { q = mix(q); return u32(q >> 8) % m; };
        for (size_t i = 0; i < 0x40000; i += 4) { u32 x = u32(q = mix(q)); memcpy(&M[i], &x, 4); }
        u32 a = 0, b = 0, d = 0, e4 = 0; const u32 B = 0x80C00000u; bool words = false;
        if (f == 0) { d = rnd(4) ? rnd(300) : rnd(9000); a = B + 0x4000 + rnd(64); b = rnd(2) ? a - 400 + rnd(800) : B + 0x10000 + rnd(64); }
        if (f == 1) { d = rnd(4) ? rnd(700) : rnd(9000); a = B + 0x4000 + rnd(256); b = rnd(2) ? rnd(1000) : 0; }
        if (f == 2) { a = B + 0x4000 + rnd(256); b = rnd(5) ? rnd(3000) : 0; }
        auto num = [&](u32 at, float x) { u32 v; memcpy(&v, &x, 4); v = __builtin_bswap32(v); memcpy(ram(at), &v, 4); }; auto some = [&] { return float(int(rnd(2000000)) - 1000000) * (rnd(3) ? 1e-6f : 1e-3f); };
        if (f == 7) { a = B + 0x100 + 4 * rnd(8); b = B + 0x200 + 4 * rnd(8); d = rnd(4) == 0 ? a : rnd(3) == 0 ? b : B + 0x300 + 4 * rnd(8); for (int i = 0; i < 12; i++) { num(a + 4 * i, some()); num(b + 4 * i, some()); } }
        if (f == 8 || f == 12) { a = B + 0x100 + 4 * rnd(8); b = rnd(2) ? a : B + 0x200 + 4 * rnd(8); for (int i = 0; i < 12; i++) num(a + 4 * i, rnd(20) ? some() : 0); if (rnd(15) == 0) for (int i = 0; i < 4; i++) num(a + 4 * i, 0); }
        if (f == 9) { a = B + 0x100 + 4 * rnd(8); b = B + 0x200 + 4 * rnd(8); for (int i = 0; i < 4; i++) num(b + 4 * i, some()); }
        if (f == 10) { a = B + 0x100 + 4 * rnd(8); b = B + 0x200 + 4 * rnd(8); d = rnd(4) == 0 ? a : rnd(3) == 0 ? b : B + 0x300 + 4 * rnd(8); for (int i = 0; i < 12; i++) num(a + 4 * i, some()); for (int i = 0; i < 16; i++) num(b + 4 * i, some()); }
        if (f == 11) { e4 = 2 + rnd(20); a = B + 0x100 + 4 * rnd(8); b = B + 0x200 + 4 * rnd(8); d = rnd(3) ? B + 0x2000 + 4 * rnd(8) : b; for (int i = 0; i < 12; i++) num(a + 4 * i, some()); for (int i = 0; i < 12 * e4; i++) num(b + 4 * i, some()); }
        static Run* r; delete r; r = new Run(L, none, 1); Run& R = *r; for (size_t i = 0; i < 0x40000; i++) R.gm.w[0x80C00000u + u32(i)] = M[words ? i ^ 3 : i];
        if (f >= 7) for (u32 from : {game::SDA2 - 31800, 0x80381680u, 0x80381688u, 0x80381690u, game::SDA - 29176, game::SDA2 - 26416, 0x80383480u}) for (u32 i = from; i < from + (from > 0x80383400u ? 6400 : 8); i++) R.gm.w[i] = L.mem[i - game::MEM1];     // 0 and 1
        for (int i = 0; i < 32; i++) { R.g.r[i] = 0x1000 + i; R.g.f[i] = R.g.p[i] = i; } R.g.cr = 0; R.g.ca = 0; R.g.ctr = 0; R.g.gk = 0; for (u32& x : R.g.gq) x = 0;
        R.g.r[1] = 0x80CF0000u; R.g.r[2] = game::SDA2; R.g.r[13] = game::SDA; R.g.lr = 0x80000100u; R.g.r[3] = a; R.g.r[4] = b; R.g.r[5] = d; R.g.r[6] = e4;
        u32 pc = game::FAST[f]; long steps = 0; try { while (pc != 0x80000100u && steps < 4000000) { if (u32 w = game::be32(&L.mem[pc - game::MEM1]); w >> 26 == 31 && (w >> 1 & 1023) == 1014) { for (u32 i = 0; i < 32; i++) R.gm.w[(u32(R.g.r[w >> 11 & 31]) & ~31u) + i] = 0; pc += 4; } else pc = R.guest(pc); steps++; R.gw.clear(); } } catch (Bad& e) { printf("%d: %s at %08X\n", f, e.s.c_str(), pc); return 1; }
       const u32 back = ((u32 (*)(u32, u32, u32, u32))ps3_fast[f])(a, b, d, e4); total += steps; string why;
        if ((f == 0 || f == 8 || f == 12) && back != u32(R.g.r[3])) why = "gives back " + to_string(back) + ", the game's " + to_string(u32(R.g.r[3]));
        for (size_t i = 0; i < 0x40000 && why.empty(); i++) if (R.gm.w[0x80C00000u + u32(i)] != M[words ? i ^ 3 : i]) { if (f >= 7 && i % 4 == 0 && !(R.gm.w[0x80C00000u + u32(i)] & 127) && !(M[i] & 127) && !M[i + 1] && !M[i + 2] && !M[i + 3]) continue;  /* +0 and -0 */ char t[80]; snprintf(t, 80, "byte %zx: %02X, the game's %02X", i, M[words ? i ^ 3 : i], R.gm.w[0x80C00000u + u32(i)]); why = t; }
        if (!why.empty() && bad++ < 12) printf("function %d run %d (%08X %08X %u): %s\n", f, n, a, b, d, why.c_str());
        if (n == 0) printf("function %d: %ld instructions of the game's\n", f, steps);
    }
    printf("%d runs differ, %lld instructions of the game's run\n", bad, total); return bad != 0;
}
