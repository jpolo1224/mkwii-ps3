// The two short ways of lift.cpp for a sine and a cosine next to what the game does (80085070, 800850E0), with the game's own table: sine <main.dol image from 0x80000000>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
static float T[256 * 4];
static float game(float f, bool cosine) { float a = fabsf(f); while (a > 65536.0f) a -= 65536.0f; const float in = a < 65535.0f ? a : 65535.0f; const uint16_t n = uint16_t(in); const float part = a - float(n); const float* t = T + 4 * (n & 255);
    if (cosine) { const float p = part * t[3]; return t[1] + p; } const float p = part * t[2], r = t[0] + p; return f < 0.0f ? -r : r; }
static float ours(float f, bool cosine) { double x = fabs(double(f)); if (!(x < 65536.0)) return game(f, cosine); const int64_t w = int64_t(x); const float part = float(x - double(w)); const float* t = T + 4 * (uint32_t(w) & 255);
    if (cosine) { const float p = part * t[3]; return t[1] + p; } const float p = part * t[2], r = t[0] + p; return double(f) >= 0.0 ? r : -r; }
int main(int, char** v) { FILE* f = fopen(v[1], "rb"); fseek(f, 0x247CF8, SEEK_SET); uint32_t b[1024]; if (fread(b, 4, 1024, f) != 1024) return 1; for (int i = 0; i < 1024; i++) { const uint32_t x = __builtin_bswap32(b[i]); memcpy(&T[i], &x, 4); }
    printf("first of the table: %g %g %g %g\n", T[0], T[1], T[2], T[3]); std::mt19937 r(1); uint64_t bad = 0, n = 0; auto one = [&](float x) { for (int c = 0; c < 2; c++) { const float a = game(x, c), o = ours(x, c); n++; if (memcmp(&a, &o, 4) && a == a) { if (bad++ < 5) printf("%.9g: %.9g, ours %.9g\n", x, a, o); } } };
    for (int i = 0; i < 20000000; i++) { one((float(r()) / 4294967296.0f - .5f) * (i & 1 ? 1024.0f : 140000.0f)); } for (int i = 0; i < 3000000; i++) { const uint32_t u = r() & 0xC8FFFFFF; float x; memcpy(&x, &u, 4); one(x); } for (float x : {0.0f, -0.0f, 65535.0f, 65535.5f, 65536.0f, -65535.996f, 1e-40f, 255.99998f, 256.0f}) one(x);
    printf("%llu compared, %llu differ\n", (unsigned long long)n, (unsigned long long)bad); return bad != 0; }
