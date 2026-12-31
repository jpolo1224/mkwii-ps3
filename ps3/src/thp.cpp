// The films' pictures, instead of the game's own decoder: that one needs 28 ms a picture on a fast phone, which is several times
// too much for a PS3. A picture is a JPEG without the zeros after its 0xFF bytes; what comes out is three textures (brightness,
// and colour twice at half the size) in tiles of 8 x 4, as the game draws them.
#include "../thp/ps3_thp.h"
#include <cmath>
#include <cstring>
#include <initializer_list>
#ifdef THP_TEST
#define GAME_THP extern "C"
#else
#include "ps3_runtime.h"
extern "C" { void dirty_mark(uint32_t, uint32_t); void gx_film_written(uint32_t); }
#endif

namespace {
struct Codes { int32_t most[18], from[18]; uint8_t values[256]; } s_codes[4];  // brightness and colour: their first numbers, then the others
alignas(16) float s_scale[4][64];
const uint8_t ORDER[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
unsigned two(const uint8_t* p) { return unsigned(p[0]) << 8 | p[1]; }
}

// 0, or the number the game's own library has for what is wrong
int thp_picture(const uint8_t* p, uint8_t* y, uint8_t* u, uint8_t* v, unsigned* pixels) {
    unsigned wide = 0, high = 0, again = 0; uint8_t quant[3] = {0, 0, 0}, codes[3] = {0, 0, 0};
    if (p[0] != 0xFF || p[1] != 0xD8) return 3;
    for (p += 2;;) {
        while (*p == 0xFF) p++;
        const unsigned kind = *p++, size = two(p); const uint8_t *q = p + 2, *const end = p + size;
        if (kind == 0xDB) while (q < end) {
            const unsigned t = *q++; if (t > 3) return 12;
            static const double turn[8] = {1.0, 1.387039845, 1.306562965, 1.175875602, 1.0, 0.785694958, 0.541196100, 0.275899379};
            for (int i = 0; i < 64; i++) s_scale[t][ORDER[i]] = float(q[i] * turn[ORDER[i] >> 3] * turn[ORDER[i] & 7]);
            q += 64;
        } else if (kind == 0xC4) while (q < end) {
            const unsigned t = *q++; if ((t & 0xEE)) return 13;
            const int at = int(t >> 4 << 1 | (t & 1)); Codes& c = s_codes[at]; const uint8_t* n = q; q += 16;
            int code = 0, count = 0;
            for (int l = 1; l <= 16; l++, code <<= 1) { c.from[l] = count - code; count += n[l - 1]; code += n[l - 1]; c.most[l] = n[l - 1] ? code - 1 : -1; }
            if (count > 256) return 13;
            std::memcpy(c.values, q, size_t(count)); q += count; thp_table(at, c.most, c.from, c.values);
        } else if (kind == 0xC0) {
            high = two(q + 1); wide = two(q + 3); if (q[0] != 8 || q[5] != 3 || (wide & 15) || (high & 15)) return 10;
            for (int i = 0; i < 3; i++) { if (q[7 + 3 * i] != (i ? 0x11 : 0x22)) return 19; quant[i] = q[8 + 3 * i] & 3; }
            if (pixels) *pixels = wide * high;
        } else if (kind == 0xDD) again = two(q);
        else if (kind == 0xDA) { for (int i = 0; i < 3; i++) codes[i] = q[2 + 2 * i] & 1; p = end; break; }
        else if (kind < 0xE0 && kind != 0xD8) return 11;
        p = end;
    }
    alignas(16) int16_t block[64]; int16_t last[3] = {0, 0, 0}; uint32_t bit = 1; unsigned left = again;
    for (unsigned row = 0; row < high; row += 16, y += 16 * wide, u += 4 * wide, v += 4 * wide)
        for (unsigned x = 0; x < wide; x += 16) {
            if (again && !left--) {  // begins anew behind a mark
                p += (bit + 6) >> 3; while (p[0] != 0xFF || (p[1] & 0xF8) != 0xD0) p++;
                p += 2; bit = 1; last[0] = last[1] = last[2] = 0; left = again - 1;
            }
            for (unsigned k = 0; k < 6; k++) {
                const unsigned c = k < 4 ? 0 : k - 3;
                thp_block(&p, &bit, block, codes[c], 2 + codes[c], &last[c]);
                if (!c) thp_idct(block, s_scale[quant[0]], y + 4 * x + 32 * (k & 1) + 8 * wide * (k >> 1), 4 * wide);
                else thp_idct(block, s_scale[quant[c]], (c == 1 ? u : v) + 2 * x, 2 * wide);
            }
        }
    return 0;
}
#ifndef THP_TEST
GAME_FUNCTION(0x801B3B0C, THPVideoDecode) {  // the picture, and where the three textures go
    const uint32_t in = c.gpr[3], y = c.gpr[4], u = c.gpr[5], v = c.gpr[6];
    unsigned size = 0;
    c.gpr[3] = !in ? 25 : !y || !u || !v ? 27 : uint32_t(thp_picture(ram(cached(in)), ram(cached(y)), ram(cached(u)), ram(cached(v)), &size));
    // nothing else says that these are new, and all three have to be seen as new at the same time
    if (!c.gpr[3]) { for (uint32_t t : {y, u, v}) gx_film_written(cached(t)); dirty_mark(cached(y), size); dirty_mark(cached(u), size / 4); dirty_mark(cached(v), size / 4); }
    return false;
}
#endif
