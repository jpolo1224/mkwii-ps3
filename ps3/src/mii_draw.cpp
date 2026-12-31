// A Mii's head, drawn by the processor for the page that makes one: the shapes and pictures are read from the player's
// disc (files/contents/RFLRes01.arc) and put together as the game does. Knows nothing of the console.
#include "miis.h"
#include <cmath>
#include <cstdio>
#include <cstring>
namespace {
constexpr float K = 1 / 256.0f;
enum { A_BEARD, A_EYE, A_BROW, A_FACE, A_SKIN, A_FOREHEAD, A_GLASS, A_GLASSES, A_HAIR, A_MASK, A_MOLE, A_LIP, A_MUSTACHE, A_NOSE, A_LINE, A_LINES, A_CAP, A_CAPS, ARCHIVES };
std::vector<uint8_t> s_res;
unsigned u16(const uint8_t* p) { return unsigned(p[0]) << 8 | p[1]; }
int s16(const uint8_t* p) { return int16_t(u16(p)); }
uint32_t u32(const uint8_t* p) { return uint32_t(u16(p)) << 16 | u16(p + 2); }
float f32(const uint8_t* p) { const uint32_t v = u32(p); float f; std::memcpy(&f, &v, 4); return f; }
const uint8_t* piece(int archive, int i) {
    if (s_res.empty()) return nullptr;
    const uint8_t* const a = &s_res[u32(&s_res[4 + 4 * size_t(archive)])]; const int n = int(u16(a));
    return i < 0 || i >= n ? nullptr : a + 8 + 4 * n + u32(a + 4 + 4 * i);
}
struct Color { float r, g, b, a; };
Color hex(uint32_t c) { return {float(c >> 24) / 255, float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255}; }
struct Texture {
    int w = 0, h = 0, side = 0, down = 0; std::vector<Color> dots;  // side, down: 2 is seen as in a mirror past its edge
    bool load(int archive, int i) {
        const uint8_t* p = piece(archive, i); if (!p) return false;
        const int form = p[0]; w = int(u16(p + 2)); h = int(u16(p + 4)); side = p[6]; down = p[7]; const uint8_t* q = p + u32(p + 28); dots.assign(size_t(w * h), Color{});
        const int bw = form == 0 ? 8 : form < 3 ? 8 : 4, bh = form == 0 ? 8 : 4;
        for (int y = 0; y < h; y += bh) for (int x = 0; x < w; x += bw) for (int b = 0; b < bh; b++) for (int a = 0; a < bw; a++) {
            Color c{};
            if (form == 0) { const float v = float((a & 1 ? *q & 15 : *q >> 4)) / 15; if (a & 1) q++; c = {v, v, v, v}; }
            else if (form == 1) { const float v = float(*q++) / 255; c = {v, v, v, v}; }
            else if (form == 2) { const float v = float(*q & 15) / 15, s = float(*q >> 4) / 15; q++; c = {v, v, v, s}; }
            else { const unsigned v = u16(q); q += 2; if (v & 0x8000) c = {float(v >> 10 & 31) / 31, float(v >> 5 & 31) / 31, float(v & 31) / 31, 1}; else c = {float(v >> 8 & 15) / 15, float(v >> 4 & 15) / 15, float(v & 15) / 15, float(v >> 12 & 7) / 7}; }
            if (x + a < w && y + b < h) dots[size_t((y + b) * w + x + a)] = c;
        }
        return true;
    }
    Color dot(int x, int y) const { x = x < 0 ? 0 : x >= w ? w - 1 : x; y = y < 0 ? 0 : y >= h ? h - 1 : y; return dots[size_t(y * w + x)]; }
    static float again(float v, int how) { if (how == 1) return v - floorf(v); if (how != 2) return v; v = fabsf(v); v -= 2 * floorf(v / 2); return v > 1 ? 2 - v : v; }
    Color at(float u, float v) const {
        u = again(u, side); v = again(v, down);
        const float x = u * float(w) - .5f, y = v * float(h) - .5f, fx = floorf(x), fy = floorf(y), s = x - fx, t = y - fy; const int i = int(fx), j = int(fy);
        const Color a = dot(i, j), b = dot(i + 1, j), c = dot(i, j + 1), d = dot(i + 1, j + 1); const float A = (1 - s) * (1 - t), B = s * (1 - t), C = (1 - s) * t, D = s * t;
        return {a.r * A + b.r * B + c.r * C + d.r * D, a.g * A + b.g * B + c.g * C + d.g * D, a.b * A + b.b * B + c.b * C + d.b * D, a.a * A + b.a * B + c.a * C + d.a * D};
    }
};
constexpr uint32_t SKIN[] = {0xf0d8c4ff, 0xffbc80ff, 0xd88850ff, 0xffb090ff, 0x985030ff, 0x522e1cff}, HAIR[] = {0x1e1a18ff, 0x382015ff, 0x552617ff, 0x704024ff, 0x727278ff, 0x49361aff, 0x7a5928ff, 0xc19f64ff},
    EYE[] = {0x000000ff, 0x7c8080ff, 0x705040ff, 0x706e40ff, 0x5868b8ff, 0x488068ff}, LIP[] = {0xbe4e26ff, 0xd83028ff, 0xcf4447ff}, MOUTH[] = {0x712a04ff, 0x781510ff, 0x7e2528ff},
    GLASSES[] = {0x101010ff, 0x603810ff, 0x981810ff, 0x203060ff, 0x905800ff, 0x605850ff},
    FAVORITE[] = {0xb84030ff, 0xf07828ff, 0xf8d820ff, 0x80c828ff, 0x007428ff, 0x204898ff, 0x40a0d8ff, 0xe86078ff, 0x702ca8ff, 0x483818ff, 0xe0e0e0ff, 0x181814ff};
constexpr uint8_t EYE_TURN[] = {0x1d, 0x1c, 0x1c, 0x1c, 0x1d, 0x1c, 0x1c, 0x1c, 0x1d, 0x1c, 0x1c, 0x1c, 0x1c, 0x1d, 0x1d, 0x1c, 0x1c, 0x1c, 0x1d, 0x1d, 0x1c, 0x1d, 0x1c, 0x1d, 0x1d, 0x1c, 0x1d, 0x1c, 0x1c, 0x1d, 0x1c, 0x1c, 0x1c, 0x1d, 0x1d, 0x1d, 0x1c, 0x1c, 0x1d, 0x1d, 0x1d, 0x1c, 0x1c, 0x1d, 0x1d, 0x1d, 0x1d, 0x1d},
    BROW_TURN[] = {0x1a, 0x1a, 0x1b, 0x19, 0x1a, 0x19, 0x1a, 0x19, 0x1c, 0x19, 0x1a, 0x18, 0x1b, 0x1b, 0x1a, 0x1a, 0x19, 0x19, 0x1a, 0x1a, 0x1b, 0x1a, 0x19, 0x1b};

// ---- the picture with eyes, brows, mouth, mustache and mole; its places are of a square of 64
struct Mask {
    enum { N = 192 }; Texture out;
    Mask() { out.w = out.h = N; out.dots.assign(N * N, Color{0, 0, 0, 0}); }
    // side 0: the middle is at x, y; -1: it ends there; 1: it begins there, seen from the other side
    template <class F> void put(const Texture& t, float x, float y, float w, float h, float turn, int side, F color) {
        const float r = turn * 0.0174532925f, c = cosf(r), s = sinf(r), k = 64.0f / N, reach = (w > h ? w : h) * 1.3f;
        const int x0 = int((x - reach) / k), x1 = int((x + reach) / k) + 1, y0 = int((y - reach) / k), y1 = int((y + reach) / k) + 1;
        for (int j = y0 < 0 ? 0 : y0; j < y1 && j < N; j++) for (int i = x0 < 0 ? 0 : x0; i < x1 && i < N; i++) {
            const float a = ((float(i) + .5f) * k - x) / .889615f, b = ((float(j) + .5f) * k - y) / .927667f; float u = (a * c + b * s) / w; const float v = (b * c - a * s) / h + .5f;
            u = side < 0 ? u + 1 : side > 0 ? 1 - u : u + .5f; if (u < 0 || u > 1 || v < 0 || v > 1) continue;
            const Color t0 = t.at(u, v), q = color(t0); if (q.a <= 0) continue; Color& d = out.dots[size_t(j * N + i)]; const float all = q.a + d.a * (1 - q.a), m = q.a / all;
            d = {d.r + (q.r - d.r) * m, d.g + (q.g - d.g) * m, d.b + (q.b - d.b) * m, all};
        }
    }
};
float one(float v) { return v > 1 ? 1 : v; }
void face(Mask& m, const Mii& x) {
    const auto g = [&](int f) { return mii_get(x, f); }; const auto size = [&](int f) { return 1 + .4f * float(g(f)); }; Texture t;
    if (g(MI_MUSTACHE) && t.load(A_MUSTACHE, g(MI_MUSTACHE))) {
        const Color c = hex(HAIR[g(MI_BEARD_COLOR)]); const auto f = [&](const Color& q) { return Color{c.r, c.g, c.b, q.a}; }; const float y = 31.763554f + 1.076094f * float(g(MI_MUSTACHE_Y)), s = size(MI_MUSTACHE_SIZE);
        m.put(t, 32, y, 4.5f * s, 9 * s, 0, -1, f); m.put(t, 32, y, 4.5f * s, 9 * s, 0, 1, f);
    }
    if (t.load(A_LIP, g(MI_LIP))) {
        const Color a = hex(LIP[g(MI_LIP_COLOR)]), b = hex(MOUTH[g(MI_LIP_COLOR)]); const float s = size(MI_LIP_SIZE);
        m.put(t, 32, 29.25885f + 1.076094f * float(g(MI_LIP_Y)), 6.1875f * s, 4.5f * s, 0, 0, [&](const Color& q) { return Color{one(q.r * a.r + q.g * b.r + q.b), one(q.r * a.g + q.g * b.g + q.b), one(q.r * a.b + q.g * b.b + q.b), q.a}; });
    }
    if (t.load(A_BROW, g(MI_BROW))) {
        const Color c = hex(HAIR[g(MI_BROW_COLOR)]); const auto f = [&](const Color& q) { return Color{c.r, c.g, c.b, q.a}; };
        const float a = 11.25f * float((g(MI_BROW_TURN) + BROW_TURN[g(MI_BROW)]) & 31), d = .889615f * float(g(MI_BROW_X)), y = 16.549807f + 1.076094f * float(g(MI_BROW_Y)), s = size(MI_BROW_SIZE);
        m.put(t, 32 - d, y, 5.0625f * s, 4.5f * s, a, -1, f); m.put(t, 32 + d, y, 5.0625f * s, 4.5f * s, 360 - a, 1, f);
    }
    if (t.load(A_EYE, g(MI_EYE))) {
        const Color c = hex(g(MI_EYE) == 9 ? 0xff8200ffu : g(MI_EYE) == 20 ? 0x00ffffffu : 0x000000ffu), b = hex(EYE[g(MI_EYE_COLOR)]);
        const auto f = [&](const Color& q) { return Color{one(q.r * c.r + q.b * b.r + q.g), one(q.r * c.g + q.b * b.g + q.g), one(q.r * c.b + q.b * b.b + q.g), q.a}; };
        const float a = 11.25f * float((g(MI_EYE_TURN) + EYE_TURN[g(MI_EYE)]) & 31), d = .889615f * float(g(MI_EYE_X)), y = 18.451525f + 1.076094f * float(g(MI_EYE_Y)), s = size(MI_EYE_SIZE);
        m.put(t, 32 - d, y, 5.34375f * s, 4.5f * s, a, -1, f); m.put(t, 32 + d, y, 5.34375f * s, 4.5f * s, 360 - a, 1, f);
    }
    if (g(MI_MOLE) && t.load(A_MOLE, 1)) {
        const Color c = hex(0x120f0fffu); const float s = size(MI_MOLE_SIZE);
        m.put(t, 17.766165f + 1.779229f * float(g(MI_MOLE_X)), 17.95986f + 1.076094f * float(g(MI_MOLE_Y)), s, s, 0, 0, [&](const Color& q) { return Color{c.r, c.g, c.b, q.a}; });
    }
}

// ---- the head
struct V { float x, y, z; };
struct Corner { float x, y, z, u, v, light; };
struct Scene {
    int w, h; std::vector<Color> dots; std::vector<float> deep; float turnC, turnS, near;
    Corner place(V p, V n, float u, float v) const {
        const auto turn = [&](V a) { return V{a.x * turnC + a.z * turnS, a.y, a.z * turnC - a.x * turnS}; };
        p = turn({p.x, p.y - 35, p.z}); n = turn(n); const float far = 260, s = far / (far - p.z) * float(h) / 88 * near;
        const float l = n.x * -.30f + n.y * .52f + n.z * .80f; return {float(w) / 2 + p.x * s, float(h) / 2 - p.y * s, p.z, u, v, .62f + .43f * (l < 0 ? 0 : l > 1 ? 1 : l)};
    }
    template <class F> void triangle(const Corner& a, const Corner& b, const Corner& c, float lean, F color) {
        const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y); if (fabsf(area) < 1e-4f) return;
        const auto low = [](float p, float q, float r) { return p < q ? p < r ? p : r : q < r ? q : r; }; const auto top = [](float p, float q, float r) { return p > q ? p > r ? p : r : q > r ? q : r; };
        int x0 = int(low(a.x, b.x, c.x)), x1 = int(top(a.x, b.x, c.x)) + 1, y0 = int(low(a.y, b.y, c.y)), y1 = int(top(a.y, b.y, c.y)) + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > w) x1 = w; if (y1 > h) y1 = h;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
            const float px = float(x) + .5f, py = float(y) + .5f, s = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area, t = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, r = 1 - s - t;
            if (s < -1e-5f || t < -1e-5f || r < -1e-5f) continue;
            const float z = a.z * s + b.z * t + c.z * r; const size_t i = size_t(y * w + x); if (z + lean < deep[i]) continue;
            Color q = color(a.u * s + b.u * t + c.u * r, a.v * s + b.v * t + c.v * r); if (q.a <= .01f) continue;
            const float l = a.light * s + b.light * t + c.light * r; q.r = one(q.r * l); q.g = one(q.g * l); q.b = one(q.b * l);
            Color& d = dots[i]; d = {d.r + (q.r - d.r) * q.a, d.g + (q.g - d.g) * q.a, d.b + (q.b - d.b) * q.a, d.a + (1 - d.a) * q.a}; if (q.a > .5f && z > deep[i]) deep[i] = z;
        }
    }
    template <class F> void shape(int archive, int i, V at, float size, bool mirrored, float lean, F color) {
        const uint8_t* p = piece(archive, i); if (!p) return; p += 4; if (archive == A_FACE) p += 36;
        const int n = int(u16(p)); if (!n) return; const uint8_t* const places = p + 2; p = places + 6 * n; const uint8_t* const normals = p + 2; p = normals + 6 * u16(p);
        const bool maps = archive == A_FACE || archive == A_MASK || archive == A_LINE || archive == A_GLASS || archive == A_CAP; const uint8_t* uv = nullptr; if (maps) { uv = p + 2; p = uv + 4 * u16(p); }
        const auto corner = [&](const uint8_t* q) {
            const uint8_t *a = places + 6 * q[0], *b = normals + 6 * q[1]; const float side = mirrored ? -1.0f : 1.0f;
            const float u = maps ? float(s16(uv + 4 * q[2])) / 8192 : 0, v = maps ? float(s16(uv + 4 * q[2] + 2)) / 8192 : 0;
            return place({at.x + side * float(s16(a)) * K * size, at.y + float(s16(a + 2)) * K * size, at.z + float(s16(a + 4)) * K * size}, {side * float(s16(b)) / 16384, float(s16(b + 2)) / 16384, float(s16(b + 4)) / 16384}, u, v);
        };
        int lists = *p++; const int step = maps ? 3 : 2;
        while (lists--) {
            const int count = p[0], kind = p[1] & 0xF8; p += 2; std::vector<Corner> c; for (int k = 0; k < count; k++, p += step) c.push_back(corner(p));
            const size_t m = c.size();
            if (kind == 0x90) for (size_t k = 0; k + 2 < m; k += 3) triangle(c[k], c[k + 1], c[k + 2], lean, color);
            else if (kind == 0x98) for (size_t k = 0; k + 2 < m; k++) triangle(c[k], c[k + 1], c[k + 2], lean, color);
            else if (kind == 0xA0) for (size_t k = 1; k + 1 < m; k++) triangle(c[0], c[k], c[k + 1], lean, color);
            else for (size_t k = 0; k + 3 < m; k += 4) { triangle(c[k], c[k + 1], c[k + 2], lean, color); triangle(c[k], c[k + 2], c[k + 3], lean, color); }
        }
    }
};
}
bool mii_draw_start(const char* arc) {
    if (!s_res.empty()) return true;
    FILE* f = fopen(arc, "rb"); if (!f) return false;
    constexpr size_t SKIP = 96, SIZE = 686372; s_res.resize(SIZE); const bool ok = !fseek(f, SKIP, SEEK_SET) && fread(s_res.data(), 1, SIZE, f) == SIZE && u16(s_res.data()) == ARCHIVES; fclose(f);
    if (!ok) std::vector<uint8_t>().swap(s_res); return ok;
}
void mii_draw_end() { std::vector<uint8_t>().swap(s_res); }
void mii_draw(const Mii& m, int side, float turn, uint8_t* rgba) {
    const auto g = [&](int f) { return mii_get(m, f); }; std::memset(rgba, 0, size_t(side * side * 4)); const uint8_t* const head = piece(A_FACE, g(MI_FACE)); if (!head) return;
    const V nose = {f32(head + 4), f32(head + 8), f32(head + 12)}, beard = {f32(head + 16), f32(head + 20), f32(head + 24)}, hair = {f32(head + 28), f32(head + 32), f32(head + 36)};
    Scene s; s.w = s.h = side * 2; s.dots.assign(size_t(s.w * s.h), Color{0, 0, 0, 0}); s.deep.assign(s.dots.size(), -1e9f); s.turnC = cosf(turn); s.turnS = sinf(turn); s.near = 1;
    const auto plain = [](Color c) { return [c](float, float) { return c; }; }; const Color skin = hex(SKIN[g(MI_SKIN)]), hairs = hex(HAIR[g(MI_HAIR_COLOR)]); const bool part = g(MI_HAIR_PART);
    Texture t; const bool look = t.load(A_SKIN, g(MI_FEATURE));
    s.shape(A_FACE, g(MI_FACE), {0, 0, 0}, 1, false, 0, [&](float u, float v) { if (!look) return skin; const Color q = t.at(u, v); return Color{skin.r + (q.r - skin.r) * q.a, skin.g + (q.g - skin.g) * q.a, skin.b + (q.b - skin.b) * q.a, 1}; });
    s.shape(A_FOREHEAD, g(MI_HAIR), hair, 1, part, 0, plain(skin)); s.shape(A_HAIR, g(MI_HAIR), hair, 1, part, 0, plain(hairs));
    if (piece(A_CAP, g(MI_HAIR)) && u16(piece(A_CAP, g(MI_HAIR)) + 4)) { Texture c; if (c.load(A_CAPS, g(MI_HAIR))) { const Color k = hex(FAVORITE[g(MI_COLOR)]); s.shape(A_CAP, g(MI_HAIR), hair, 1, part, 0, [&](float u, float v) { const Color q = c.at(u, v); return Color{(k.r + 1) * q.r / 2, (k.g + 1) * q.g / 2, (k.b + 1) * q.b / 2, 1}; }); } }
    s.shape(A_BEARD, g(MI_BEARD), beard, 1, false, 0, plain(hex(HAIR[g(MI_BEARD_COLOR)])));
    const V tip = {nose.x, nose.y - 1.5f * float(g(MI_NOSE_Y) - 8), nose.z}; const float size = .4f + .175f * float(g(MI_NOSE_SIZE)); s.shape(A_NOSE, g(MI_NOSE), tip, size, false, 0, plain(skin));
    Mask* const mask = new Mask; face(*mask, m); s.shape(A_MASK, g(MI_FACE), {0, 0, 0}, 1, false, .05f, [&](float u, float v) { return mask->out.at(u, v); }); delete mask;
    if (t.load(A_LINES, g(MI_NOSE))) s.shape(A_LINE, g(MI_NOSE), tip, size, false, .05f, [&](float u, float v) { return Color{0, 0, 0, t.at(u, v).a}; });
    if (g(MI_GLASSES) && t.load(A_GLASSES, g(MI_GLASSES))) { const Color k = hex(GLASSES[g(MI_GLASSES_COLOR)]); s.shape(A_GLASS, 0, {nose.x, nose.y + 5 - 1.5f * float(g(MI_GLASSES_Y) - 11), nose.z + 2}, .4f + .15f * float(g(MI_GLASSES_SIZE)), false, .05f, [&](float u, float v) { const Color q = t.at(u, v); return Color{k.r * q.r, k.g * q.g, k.b * q.b, q.a}; }); }
    for (int y = 0; y < side; y++) for (int x = 0; x < side; x++) {
        Color c{0, 0, 0, 0}; for (int k = 0; k < 4; k++) { const Color& d = s.dots[size_t((2 * y + k / 2) * s.w + 2 * x + k % 2)]; c.r += d.r * d.a; c.g += d.g * d.a; c.b += d.b * d.a; c.a += d.a; }
        uint8_t* const o = rgba + 4 * (y * side + x); if (c.a <= 0) continue; o[0] = uint8_t(one(c.r / c.a) * 255 + .5f); o[1] = uint8_t(one(c.g / c.a) * 255 + .5f); o[2] = uint8_t(one(c.b / c.a) * 255 + .5f); o[3] = uint8_t(c.a / 4 * 255 + .5f);
    }
}
