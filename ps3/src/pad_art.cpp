// The controller the game shows is a PS3's: its pictures of a GameCube controller and of that one's buttons are drawn as a
// DualShock 3 and its buttons, by what each does in the player's own settings, three times as fine. In the menu for the
// controls the lines go to where those buttons are, and the controllers there are none of are gone from it.
#include "hd_textures.h"
#include "menu.h"
#include "ps3_runtime.h"
#include "pad_art.inc"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <rsx/rsx.h>
#include <zlib.h>
#include "../gx/src/video/rsx/vram.h"  // after rsx.h: all graphics memory is handed out by the renderer
extern "C" uint32_t pad_picture_mark(const uint8_t* raw, uint32_t bytes);

namespace {
// ---- the game's pictures: by format, size and a mark of a few of their bytes
enum Kind { SHEET, ONE, TITLE, KEY };  // KEY: the button that does what this one of a GameCube controller's does
const struct { uint8_t fmt; uint16_t w, h; uint32_t mark; Kind kind; Art art; uint8_t scale, act; } GAMES[] = {
    {5, 256, 256, 0xF3423428u, ONE, ART_BODY, 2, 0}, {3, 256, 256, 0xE8672C63u, ONE, ART_GLOW, 1, 0},
    {5, 40, 40, 0xC3064829u, KEY, ARTS, 3, ACT_A}, {5, 40, 40, 0xC4BDA770u, KEY, ARTS, 3, ACT_L}, {5, 40, 40, 0x811D4448u, KEY, ARTS, 3, ACT_R},
    {5, 40, 40, 0x29271415u, KEY, ART_STICKL, 3, 0},
    {5, 128, 256, 0x93002BF1u, KEY, ART_BODY, 2, 0}  /* the Wii Remotes that wait for players */};
constexpr int N = sizeof GAMES / sizeof *GAMES;
struct Made { uint32_t* data; HdView v; uint32_t drawn, again; std::unique_ptr<uint32_t[]> was; };
Made s_made[N];
struct Old { void* p; uint32_t frame; } s_old[2 * N];  // free once no picture on its way to the screen can use them
uint32_t s_frame; int s_set[S_COUNT];

using Row = void (*)(void* to, uint32_t y, const uint32_t* dots, uint32_t w);
bool unpack(Art a, void* to, Row row) {  // row by row: graphics memory is slow to read back
    z_stream z{}; z.next_in = const_cast<Bytef*>(k_art[a].z); z.avail_in = k_art[a].n; if (inflateInit(&z) != Z_OK) return false;
    static uint32_t line[600]; const uint32_t w = k_art[a].w; uint8_t was[4] = {}; bool ok = true;
    for (uint32_t y = 0; y < k_art[a].h && ok; y++) {
        uint8_t* b = reinterpret_cast<uint8_t*>(line); z.next_out = b; z.avail_out = w * 4; const int r = inflate(&z, Z_SYNC_FLUSH); ok = !z.avail_out && (r == Z_OK || r == Z_STREAM_END);
        for (uint32_t i = 0; i < w * 4; i++) b[i] = was[i & 3] = uint8_t(b[i] + was[i & 3]);
        if (ok) row(to, y, line, w);
    }
    inflateEnd(&z); return ok;
}

// ---- the sheet of buttons: where each is on it, and what stays (the stick, the directions, an arrow) from the game's own
struct Place { int act; uint8_t x, y, w, h; };   // act -1: the yellow stick
const Place PLACES[] = {{ACT_Y, 4, 27, 33, 22}, {ACT_X, 40, 40, 23, 33}, {ACT_A, 1, 94, 38, 37}, {ACT_B, 40, 106, 25, 25}, {-1, 40, 78, 25, 25}, {ACT_L, 70, 46, 48, 31}, {ACT_R, 70, 79, 49, 31}, {ACT_Z, 67, 113, 52, 16}};
const struct { int id; Art art; } BUTTONS[] = {{S_CROSS, ART_CROSS}, {S_CIRCLE, ART_CIRCLE}, {S_SQUARE, ART_SQUARE}, {S_TRIANGLE, ART_TRIANGLE}, {S_L1, ART_L1}, {S_R1, ART_R1}, {S_L2, ART_L2}, {S_R2, ART_R2}};
constexpr uint32_t SW = 120, SH = 132, F = 3;

void put(uint32_t* to, Art a, float x, float y, float w, float h, uint32_t pitch = SW * F) {  // in the middle of a place, as large as fits
    const uint32_t aw = k_art[a].w, ah = k_art[a].h; std::unique_ptr<uint32_t[]> from(new uint32_t[aw * ah]);
    if (!unpack(a, from.get(), [](void* t, uint32_t r, const uint32_t* d, uint32_t n) { std::memcpy(static_cast<uint32_t*>(t) + r * n, d, n * 4); })) return;
    const float k = std::min(w / aw, h / ah); const uint32_t dw = uint32_t(aw * k), dh = uint32_t(ah * k), x0 = uint32_t(x + (w - dw) / 2), y0 = uint32_t(y + (h - dh) / 2);
    for (uint32_t v = 0; v < dh; v++) for (uint32_t u = 0; u < dw; u++) {
        const float l = u / k, r = (u + 1) / k, t = v / k, b = (v + 1) / k; float c[4] = {}, all = 0;
        for (uint32_t q = uint32_t(t); q < ah && q < b; q++) for (uint32_t p = uint32_t(l); p < aw && p < r; p++) {
            const float part = (std::min(r, p + 1.0f) - std::max(l, float(p))) * (std::min(b, q + 1.0f) - std::max(t, float(q))); if (part <= 0) continue;
            const uint32_t d = from[q * aw + p]; const float o = (d >> 24) * part; all += part; c[0] += o; for (int i = 1; i < 4; i++) c[i] += o * (d >> (24 - 8 * i) & 255); }
        const uint32_t o = all > 0 ? uint32_t(c[0] / all + 0.5f) : 0;
        to[(y0 + v) * pitch + x0 + u] = c[0] > 0 ? o << 24 | uint32_t(c[1] / c[0] + 0.5f) << 16 | uint32_t(c[2] / c[0] + 0.5f) << 8 | uint32_t(c[3] / c[0] + 0.5f) : 0;
    }
}
bool sheet(const uint32_t* was, uint32_t* out) {
    std::unique_ptr<uint32_t[]> all(new uint32_t[SW * SH * F * F]); uint32_t* to = all.get();
    for (uint32_t y = 0; y < SH * F; y++) for (uint32_t x = 0; x < SW * F; x++) {
        const float u = std::clamp((x + 0.5f) / F - 0.5f, 0.0f, SW - 1.0f), v = std::clamp((y + 0.5f) / F - 0.5f, 0.0f, SH - 1.0f); const uint32_t a = uint32_t(u), b = uint32_t(v), a1 = std::min(a + 1, SW - 1), b1 = std::min(b + 1, SH - 1); const float fu = u - a, fv = v - b;
        const uint32_t d[4] = {was[b * SW + a], was[b * SW + a1], was[b1 * SW + a], was[b1 * SW + a1]}; const float k[4] = {(1 - fu) * (1 - fv), fu * (1 - fv), (1 - fu) * fv, fu * fv}; float c[4] = {};
        for (int i = 0; i < 4; i++) { const float o = k[i] * (d[i] >> 24); c[0] += o; for (int j = 1; j < 4; j++) c[j] += o * (d[i] >> (24 - 8 * j) & 255); }
        to[y * SW * F + x] = c[0] < 0.5f ? 0 : uint32_t(c[0] + 0.5f) << 24 | uint32_t(c[1] / c[0] + 0.5f) << 16 | uint32_t(c[2] / c[0] + 0.5f) << 8 | uint32_t(c[3] / c[0] + 0.5f);
    }
    for (const Place& p : PLACES) {
        const uint32_t x0 = p.x ? p.x - 1u : 0, x1 = std::min<uint32_t>(p.x + p.w + 1u, SW);
        for (uint32_t y = (p.y - 1u) * F; y < std::min<uint32_t>(p.y + p.h + 1u, SH) * F; y++) std::memset(to + y * SW * F + x0 * F, 0, (x1 - x0) * F * 4);
        Art has[2]; int n = 0; if (p.act < 0) has[n++] = ART_STICKL; else for (auto& b : BUTTONS) if (n < 2 && set[b.id] == p.act) has[n++] = b.art;
        const float x = p.x * F, y = p.y * F, w = p.w * F, h = p.h * F;
        if (n == 2 && p.w > 2 * p.h) { put(to, has[0], x, y, w / 2 - 2, h); put(to, has[1], x + w / 2 + 2, y, w / 2 - 2, h); } else if (n) put(to, has[0], x, y, w, h);
    }
    std::memcpy(out, to, SW * SH * F * F * 4); return true;
}
// Of the buttons that do this the first, one on top of the controller for what is on top there too
int button(int act) {
    static const int TOP[] = {S_L1, S_R1, S_L2, S_R2, S_CROSS, S_CIRCLE, S_SQUARE, S_TRIANGLE}, FACE[] = {S_CROSS, S_CIRCLE, S_SQUARE, S_TRIANGLE, S_L1, S_R1, S_L2, S_R2};
    for (int id : act == ACT_L || act == ACT_R ? TOP : FACE) if (set[id] == act) return id; return -1;
}
void drop(Made& m) { for (Old& o : s_old) if (!o.p) { o = {m.data, s_frame}; m.data = nullptr; return; } }
bool fill(int id) {
    Made& m = s_made[id]; const auto& g = GAMES[id];
    if (g.kind == SHEET) return m.was && sheet(m.was.get(), m.data);
    if (g.kind == KEY) {  // graphics memory is slow to read: made beside it
        const uint32_t w = g.w * g.scale, h = g.h * g.scale; std::unique_ptr<uint32_t[]> all(new uint32_t[w * h]()); Art a = g.art;
        if (a == ARTS) { const int id = button(g.act); for (auto& b : BUTTONS) if (b.id == id) a = b.art; }
        if (a != ARTS) put(all.get(), a, 0, 0, w, h, w); std::memcpy(m.data, all.get(), w * h * 4); return true;
    }
    if (g.kind == ONE) return unpack(g.art, m.data, [](void* t, uint32_t y, const uint32_t* d, uint32_t w) { std::memcpy(static_cast<uint32_t*>(t) + y * w, d, w * 4); });
    std::memset(m.data, 0, m.v.pitch * m.v.h);  // letters: light and opacity are one, and the first of the names is the only one left
    return unpack(g.art, m.data, [](void* t, uint32_t y, const uint32_t* d, uint32_t w) { uint32_t* o = static_cast<uint32_t*>(t) + y * w; for (uint32_t x = 0; x < w; x++) o[x] = (d[x] >> 24) * 0x01010101u; });
}
bool make(int id) {
    Made& m = s_made[id]; const auto& g = GAMES[id]; if (m.data) return true; if (int32_t(s_frame - m.again) < 0) return false;
    const uint32_t w = g.w * g.scale, h = g.h * g.scale; uint32_t offset; m.again = s_frame + 600; const uint64_t t = ticks();
    m.data = static_cast<uint32_t*>(rsxMemalign(128, w * h * 4)); if (!m.data) return false;
    m.v = {}; m.v.w = w; m.v.h = h; m.v.pitch = w * 4; m.v.levels = 1; m.v.linear = 1; m.v.argb = 1;
    if (rsxAddressToOffset(m.data, &offset) || !fill(id)) { rsxFree(m.data); m.data = nullptr; return false; }
    m.v.offset = offset; m.drawn = s_frame; ps3_log("[pad] picture %d made in %.1f ms\n", id, double(ticks() - t) / 79800.0); return true;
}

// ---- the game's files for its menus, just unpacked: where the lines go on the pause menu's controller, and the words
struct Spot { int what; float x, y; };  // on the controller's picture, 256 by 256; what -1: the left stick
const Spot SPOTS[] = {{S_CROSS, 190, 130}, {S_CIRCLE, 207.4f, 113.8f}, {S_SQUARE, 172, 113.8f}, {S_TRIANGLE, 189.6f, 97.3f}, {S_L1, 66, 84}, {S_R1, 187.6f, 84}, {S_L2, 66, 74}, {S_R2, 187.6f, 74}, {-1, 95, 142.5f}};
const struct { char name[8]; float x, y; int act; } LINES[] = {{"line_s", -109.5f, -20.4f, -1}, {"line_b", 114.6f, -24.5f, ACT_A}, {"line_z", -47.8f, 118.9f, ACT_L}, {"line_a", 45.6f, 115.0f, ACT_R}};  // the end at the name
void lines(uint32_t f, uint32_t size) {
    for (uint32_t p = f + 16, k = at<uint16_t>(f + 14); k-- && p + 8 < f + size; p += at(p + 4)) if (at(p) == 0x70696331u) for (const auto& l : LINES) {  // "pic1"
        if (std::strcmp(reinterpret_cast<const char*>(ram(p + 12)), l.name)) continue;
        const Spot* s = nullptr; const int id = l.act < 0 ? -1 : button(l.act); if (l.act < 0 || id >= 0) for (const Spot& q : SPOTS) if (q.what == id) s = &q;
        if (!s) { at<uint8_t>(p + 8) &= 0xFE; continue; }  // no button does this
        float x = (s->x - 128) * 198 / 256, y = 47.8f - (s->y - 128) * 198 / 256, dx = l.x - x, dy = l.y - y;
        if (s->y > 90) { const float far = sqrtf(dx * dx + dy * dy), k = (s->what < 0 ? 9 : 7) / std::max(far, 9.0f); x += dx * k; y += dy * k; dx = l.x - x; dy = l.y - y; }  // up to its edge
        at<float>(p + 36) = (x + l.x) / 2; at<float>(p + 40) = (y + l.y) / 2; at<float>(p + 56) = atan2f(dy, dx) * 57.29578f; at<float>(p + 68) = sqrtf(dx * dx + dy * dy);
    }
}
// "the A Button" with the sign for it, which is a PS3's (pad_pictures.inc). It takes more room: the words that need it move to
// where words lie that this game never says here (a European television, the Wii Menu's messages, a Wii Wheel), and to where
// those lay that moved before them.
void words(uint32_t f, uint32_t size) {
    uint32_t info = 0, text = 0, ids = 0; for (uint32_t p = f + 32; p + 8 <= f + size && at(p + 4) >= 8; p += at(p + 4)) { if (at(p) == 0x494E4631u) info = p; if (at(p) == 0x44415431u) text = p + 8; if (at(p) == 0x4D494431u) ids = p; }
    if (!info || !text || !ids) return; const uint32_t n = at<uint16_t>(info + 8), each = at<uint16_t>(info + 10);
    const auto next = [](uint32_t q) { return at<uint16_t>(q) == 0x1A ? q + std::max<uint32_t>(at<uint8_t>(q + 2), 2) : q + 2; };
    const auto never = [&](uint32_t i) { const uint32_t id = at(ids + 16 + i * 4); return id == 0x1E14 || id == 0x212A || id == 0x212B || id == 0x26B0; };
    const auto is = [&](uint32_t q, const char16_t* what) { for (; *what; what++, q += 2) if (at<uint16_t>(q) != *what) return false; return true; };
    struct { uint32_t from, to; } room[20]; unsigned rooms = 0;
    for (uint32_t i = 0; i < n; i++) if (never(i)) {
        uint32_t q = text + at(info + 16 + i * each); if (!at<uint16_t>(q)) continue; const uint32_t from = q; while (q < f + size && at<uint16_t>(q)) q = next(q);
        at<uint16_t>(from) = 0; if (rooms < 8) room[rooms++] = {from + 2, q + 2}; }
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t from = text + at(info + 16 + i * each); uint32_t q = from, hit = 0; if (never(i)) continue;
        for (uint32_t g = from; g < f + size && at<uint16_t>(g); g = next(g)) if (is(g, u"Nintendo GameCube")) {  // and what follows it, a space or a new line
            uint32_t e = g + 36; while (e < f + size && at<uint16_t>(e)) e = next(e); std::memmove(ram(g), ram(g + 36), e + 2 - (g + 36)); break; }
        for (; q < f + size && at<uint16_t>(q); q = next(q)) { if (!hit && is(q, u"the A Button")) hit = q + 8; if (is(q, u"Add a Wii Remote")) for (int k = 0; k < 10; k++) at<uint16_t>(q + 12 + k * 2) = u"Controller"[k]; }
        if (!hit) continue; const uint32_t bytes = q + 2 - from + 6; unsigned r = 0; while (r < rooms && room[r].to - room[r].from < bytes) r++; if (r == rooms) continue;
        uint32_t to = room[r].from; room[r].from += bytes; at(info + 16 + i * each) = to - text; std::memcpy(ram(to), ram(from), hit - from); to += hit - from;
        at<uint16_t>(to) = 0x1A; at<uint16_t>(to + 2) = 0x0801; at<uint16_t>(to + 4) = 0; at<uint16_t>(to + 6) = 0xF034; to += 8;
        std::memcpy(ram(to), ram(hit + 2), q + 2 - (hit + 2)); if (rooms < 20) room[rooms++] = {from, q + 2};
    }
}
void menus(uint32_t f) {
    if (at(f) != 0x55AA382Du) return; const uint32_t root = f + at(f + 4), n = at(root + 8), names = root + n * 12; if (n > 20000) return;
    for (uint32_t i = 1; i < n; i++) { const uint32_t e = root + i * 12; if (at(e) >> 24) continue;
        const char* name = reinterpret_cast<const char*>(ram(names + (at(e) & 0xFFFFFF))); const uint32_t a = f + at(e + 4), z = at(e + 8); 
        if (!std::strcmp(name, "controller_info_gc_con.brlyt")) lines(a, z); else if (!std::strcmp(name, "Common.bmg") || !std::strcmp(name, "Menu.bmg")) words(a, z); }
}
}
// The game's own unpacking (EGG::Decomp::decodeSZS), whole: it goes byte by byte there as well
GAME_FUNCTION(0x80218B8C, decodeSZS) {
    const uint8_t* s = ram(c.gpr[3]); uint8_t* const d = ram(c.gpr[4]); const uint32_t size = at(c.gpr[3] + 4); s += 16;
    for (uint32_t o = 0; o < size;) { uint32_t bits = *s++; for (int k = 0; k < 8 && o < size; k++, bits <<= 1) {
        if (bits & 0x80) { d[o++] = *s++; continue; }
        const uint32_t w = uint32_t(s[0]) << 8 | s[1]; s += 2; const uint32_t back = (w & 0xFFF) + 1; uint32_t m = w >> 12; m = m ? m + 2 : *s++ + 18u;
        const uint8_t* q = d + o - back; uint8_t* t = d + o; o += m; while (m--) *t++ = *q++;
    } }
    c.gpr[3] = size; return false;
}
// Every archive comes by here before anything is taken out of it, however it was unpacked (ARCInitHandle)
GAME_FUNCTION(0x80124460, ARCInitHandle) {
    const uint32_t f = c.gpr[3], h = c.gpr[4], root = f + at(f + 4), n = at(root + 8); menus(f);
    at(h) = f; at(h + 4) = root; at(h + 8) = f + at(f + 12); at(h + 12) = n; at(h + 16) = root + n * 12; at(h + 20) = at(f + 8); at(h + 24) = 0; c.gpr[3] = 1; return false;
}

// ---- for the renderer, on its thread
int hd_find(const void* data, uint32_t bytes, uint32_t fmt, uint32_t w, uint32_t h, int, const void* tlut, uint32_t tlutBytes) {
    uint32_t mark = 0; bool have = false;
    for (int i = 0; i < N; i++) {
        const auto& g = GAMES[i]; if (g.w != w || g.h != h || g.fmt != fmt) continue;
        const uint8_t* raw = static_cast<const uint8_t*>(data); if (!have) { mark = pad_picture_mark(raw, bytes); have = true; }
        if (mark != g.mark) continue;
        Made& m = s_made[i];
        if (g.kind == SHEET && !m.was) {  // C8 with RGB5A3, in blocks of 8 by 4
            if (tlutBytes < 512) return -1;
            const uint16_t* pal = static_cast<const uint16_t*>(tlut); m.was.reset(new uint32_t[SW * SH]); const uint8_t* p = raw;
            for (uint32_t by = 0; by < SH; by += 4) for (uint32_t bx = 0; bx < SW; bx += 8) for (uint32_t y = 0; y < 4; y++) for (uint32_t x = 0; x < 8; x++) {
                const uint32_t c = pal[*p++], r = c >> 10 & 31, q = c >> 5 & 31, b = c & 31;
                m.was[(by + y) * SW + bx + x] = c & 0x8000 ? 0xFF000000u | (r * 255 / 31) << 16 | (q * 255 / 31) << 8 | b * 255 / 31 : ((c >> 12 & 7) * 255 / 7) << 24 | ((c >> 8 & 15) * 17) << 16 | ((c >> 4 & 15) * 17) << 8 | (c & 15) * 17; }
        }
        make(i); return i;
    }
    return -1;
}
int hd_view(int id, uint32_t, uint32_t, HdView* v) { Made& m = s_made[id]; if (!make(id)) return 0; m.drawn = s_frame; *v = m.v; return 1; }
int hd_drop(void) { int any = 0; for (Made& m : s_made) if (m.data && s_frame - m.drawn >= 4) { drop(m); m.again = s_frame + 600; any = 1; } return any; }
int hd_tick(uint32_t frame) {
    s_frame = frame; for (Old& o : s_old) if (o.p && frame - o.frame > 6) { rsxFree(o.p); o.p = nullptr; }
    int fresh = 0;
    if (std::memcmp(s_set + S_CROSS, set + S_CROSS, (S_R2 - S_CROSS + 1) * sizeof(int))) {  // other buttons do these things now
        std::memcpy(s_set, set, sizeof s_set); for (int i = 0; i < N; i++) if (s_made[i].data && (GAMES[i].kind == SHEET || GAMES[i].kind == KEY)) { fill(i); fresh = 1; } }
    static uint32_t made; uint32_t now = 0;
    for (Made& m : s_made) { if (m.data && frame - m.drawn > 900) { drop(m); m.again = frame; } now += m.data != nullptr; }
    if (now != made) { made = now; fresh = 1; }
    return fresh;
}
