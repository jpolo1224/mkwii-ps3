// draw <disc folder> <memory from 80000000> <memory from 90000000> [rows] [seed]: what comes before a shape is drawn
// (ps3/src/fast_draw.cpp) against the game's own instructions, with the materials and shapes that lie in a recorded memory:
// what goes to the graphics chip and every byte left behind must agree, over rows of shapes, as each leaves out what is set already.
#define main sim_main
#include "sim.cpp"
#undef main
#include <map>
static vector<uint8_t> A1, A2, B1, B2;     // the game's memory and ours
static uint8_t s_none[8];
static uint8_t* in(vector<uint8_t>& m1, vector<uint8_t>& m2, u32 a) { if (a >= 0x80000000u && a - 0x80000000u < m1.size()) return &m1[a - 0x80000000u]; if (a >= 0x90000000u && a - 0x90000000u < m2.size()) return &m2[a - 0x90000000u]; throw Bad{"memory outside: " + to_string(a >> 16)}; }
static uint8_t* theirs(u32 a) { return in(A1, A2, a); } static uint8_t* mem(u32 a) { return in(B1, B2, a); }
static u32 s_pc; static vector<u32> s_wrote; static vector<uint8_t> s_out;
#define FAST_TEST
using std::uint32_t;
namespace ours {
inline u32 r8(u32 a) { return *mem(a); } inline u32 r16(u32 a) { return r8(a) << 8 | r8(a + 1); } inline u32 r32(u32 a) { return r16(a) << 16 | r16(a + 2); }
inline void w8(u32 a, u32 v) { *mem(a) = uint8_t(v); s_wrote.push_back(a); } inline void w16(u32 a, u32 v) { w8(a, v >> 8); w8(a + 1, v); } inline void w32(u32 a, u32 v) { w16(a, v >> 16); w16(a + 2, v); }
inline void soon(u32) {}
struct Fifo { vector<uint8_t> o; void end() { s_out.insert(s_out.end(), o.begin(), o.end()); o.clear(); } void b(u32 v) { o.push_back(uint8_t(v)); } void h(u32 v) { b(v >> 8); b(v); } void w(u32 v) { h(v >> 16); h(v); } void bp(u32 v) { b(0x61); w(v); } void xf(u32 r, u32 v) { b(0x10); w(r); w(v); } };
#include "../../ps3/src/fast_draw.cpp"
}
constexpr u32 STACK = 0x93F80000u, BOX = 0x93F90000u;
constexpr u32 PIECE[3] = {0x801A1A8Cu, 0x801A1D2Cu, 0x801A1ED8u}, TO[6] = {0, 0x801A1C7Cu, 0x801A1E3Cu, 0x801A1ED8u, 0x801A1FF8u, 0x801A1D2Cu};
int main(int c, char** v) {
    static Lift L; if (c < 4 || !L.load(v[1])) return 1; L.run(); static vector<u32> none; auto rd = [](const char* n) { vector<uint8_t> b; if (FILE* f = fopen(n, "rb")) { fseek(f, 0, 2); b.resize(ftell(f)); fseek(f, 0, 0); if (fread(b.data(), 1, b.size(), f) != b.size()) b.clear(); fclose(f); } return b; };
    const vector<uint8_t> M1 = rd(v[2]), M2 = rd(v[3]); A1 = B1 = M1; A2 = B2 = M2; const int rows = c > 4 ? atoi(v[4]) : 40, seed = c > 5 ? atoi(v[5]) : 1; using namespace ours;
    // the models
    struct Model { u32 at; vector<u32> mats, shapes; }; vector<Model> models;
    auto dict = [&](u32 mdl, u32 o) { vector<u32> r; try { const u32 off = r32(mdl + o); if (!off || off > 0x400000) return r; const u32 d = mdl + off, n = r32(d + 4); if (n > 400) return r; for (u32 i = 0; i < n; i++) { const u32 e = r32(d + 8 + 16 * (i + 1) + 12); if (e < 0x800000) r.push_back(d + e); } } catch (Bad&) { r.clear(); } return r; };
    for (int s = 0; s < 2; s++) { const auto& m = s ? M2 : M1; const u32 base = s ? 0x90000000u : 0x80000000u; for (u32 i = 0; i + 64 < m.size(); i += 32) if (!memcmp(&m[i], "MDL0", 4)) { Model x{base + i, dict(base + i, 40), dict(base + i, 48)}; vector<u32> good; for (u32 t : x.mats) try {   // what is left of models that were thrown away has been written over
            bool ok = r32(t + 56) < 0x100000 && r32(t + 40) < 0x100000 && !(r32(t + 40) & 31); for (int i = 0; i < 8; i++) { if (r32(t + 420) >> 4 * i & 1 && (r8(t + 420 + 52 * i + 170) > 7 || r8(t + 420 + 52 * i + 171) > 1)) ok = false; if (r32(t + 60) >> i & 1 && (r32(t + 88 + 32 * i) > 7 || r32(t + 84 + 32 * i) > 14)) ok = false; } if (ok) good.push_back(t); } catch (Bad&) {} x.mats = good; if (!x.mats.empty() && !x.shapes.empty()) models.push_back(x); } }
    size_t nm = 0, ns = 0; for (auto& m : models) nm += m.mats.size(), ns += m.shapes.size(); printf("%zu models, %zu materials, %zu shapes\n", models.size(), nm, ns); if (models.empty()) return 1;
    int bad = 0; map<string, long> ways; long long steps = 0; long calls = 0;
    for (int row = 0; row < rows && bad < 12; row++) {
        A1 = B1 = M1; A2 = B2 = M2; u64 q = mix(u64(seed) * 100003 + row); auto rnd = [&](u32 m) { q = mix(q); return u32(q >> 8) % m; };
        s_out.clear(); s_wrote.clear(); Run R(L, none, 1); R.gm.flat = theirs; for (u32& x : R.g.gq) x = 0; const u32 kinds[8] = {0, 0, 0x40004, 0x50005, 0x60006, 0x70007, 0, 0}; for (int i = 0; i < 8; i++) R.g.gq[i] = kinds[i]; R.g.gk = 0xFF;
        const u32 gx = r32(game::SDA2 - 23408); auto set = [&](u32 a, u32 val, int n) { for (int i = 0; i < n; i++) *mem(a + i) = *theirs(a + i) = uint8_t(val >> 8 * (n - 1 - i)); };
        for (u32 i = 0; i < 0x8000; i += 4) set(BOX + 0x2000 + i, fb(float(int(rnd(2000)) - 1000) / 300.f), 4); for (int i = 0; i < 2; i++) set(S + 560 + 4 * i, BOX + 0x2000, 4);   // the bones as the camera sees them
        // a few models at a time, as a scene has them
        vector<size_t> few; for (int i = 0; i < 4; i++) few.push_back(rnd(models.size()));
        for (int n = 0; n < 60 && bad < 12; n++) {
            const Model& m = models[few[rnd(4)]]; const Model& o = models[few[rnd(4)]]; const u32 mat = rnd(40) ? m.mats[rnd(m.mats.size())] : 0, shape = rnd(60) ? m.shapes[rnd(m.shapes.size())] : 0;
            // what else the game does between two shapes
            for (int k = rnd(4) ? 0 : 1 + rnd(3); k; k--) switch (rnd(16)) {
                case 0: set(S + 8, r32(S + 8) & ~(1u + rnd(7)), 4); break; case 1: set(S + 12, rnd(4), 4); break; case 2: set(S + 384, rnd(256), 1); break; case 3: set(S + 512, rnd(256), 2); break; case 4: set(S + 2624, rnd(4), 4); break;
                case 5: set(STEPS, 0, 4); break; case 6: set(DEPTH, rnd(2), 4); break; case 7: set(STILL, rnd(2) ? 0 : rnd(256), 4); break; case 8: set(NORMALS, rnd(2), 1); break; case 9: set(LISTS, rnd(2), 1); break;
                case 10: set(gx, rnd(3) ? 1 : 0, 4); break; case 11: set(gx + 1532, rnd(2), 4); break; case 12: set(gx + 1532, rnd(32), 4); break; case 13: for (int i = 0; i < 3; i++) set(S + 516 + 4 * i, 0, 4); break; case 14: set(S + 112 + rnd(8), rnd(9) ? rnd(8) : 255, 1); break;
                default: { const u32 f = S + 2632 + 48 * rnd(4), kind = rnd(9); static const u32 k_[9] = {0, 2, 4, 5, 6, 7, 10, 12, 13}; set(f, k_[kind], 4); const float a[4] = {float(rnd(900)), float(900 + rnd(9000)), rnd(2) ? 1.0f : 0.1f + rnd(9), float(1000 + rnd(90000))}; for (int i = 0; i < 4; i++) set(f + 4 + 4 * i, fb(rnd(30) ? a[i] : a[0]), 4); set(f + 20, u32(mix(q)), 4); set(f + 24, rnd(2), 1); set(f + 26, rnd(700), 2); for (int i = 0; i < 10; i++) set(f + 28 + 2 * i, rnd(5000), 2); set(S + 2624, 1, 4); }
            }
            const u32 box = BOX + 0x100 * (n & 15); set(box, mat, 4); set(box + 4, shape, 4); u32 other = 0;
            if (rnd(3) == 0) { other = box + 16; const u32 om = o.mats[rnd(o.mats.size())], ol = om + r32(om + 56), oi = r32(om + 40); const u32 from[14] = {om + 60, om + 320, om + 20, oi ? om + oi : 0, ol, ol + 32, ol + 160, om + 1004, ol + 224, om + 28, om + 420, rnd(20) ? 0 : box, rnd(20) ? 0 : box, rnd(20) ? 0 : box}; for (int i = 0; i < 14; i++) set(other + 4 * i, i > 10 || rnd(2) ? from[i] : 0, 4); }
            const u32 general = mat ? (other && r32(other + 36) ? r32(other + 36) : mat + 28) : 0; if (general && !rnd(6)) set(general + 2, rnd(5) - 1, 1); if (general && !rnd(9)) set(general + 1, rnd(3) - 1, 1);
            const u32 flags = 1 | (rnd(12) ? 0 : 2) | (rnd(30) ? 0 : 4) | rnd(2) << 3, call = rnd(3) ? 0 : box + 0x80;
            string trace; auto check = [&](const char* where) {
                string why; vector<uint8_t> is;
                for (auto& w : R.gw) if (w.a >> 8 == 0xCC0080) for (int i = w.n - 1; i >= 0; i--) is.push_back(uint8_t(w.v >> 8 * i)); else if (w.a < STACK - 0x8000 || w.a >= STACK) for (int i = 0; i < w.n; i++) s_wrote.push_back(w.a + i);
                size_t i = 0; while (i < is.size() && i < s_out.size() && is[i] == s_out[i]) i++;
                if (i < is.size() || i < s_out.size()) { char t[200]; snprintf(t, 200, "commands differ at %zu (%zu bytes, ours %zu):", i, is.size(), s_out.size()); why = t; for (size_t j = i > 5 ? i - 5 : 0; j < i + 9; j++) { snprintf(t, 200, " %02X/%02X", j < is.size() ? is[j] : 0, j < s_out.size() ? s_out[j] : 0); why += t; } }
                for (u32 a : s_wrote) if (*theirs(a) != *mem(a) && why.empty()) { char t[120]; snprintf(t, 120, "memory at %08X: %08X, ours %08X", a & ~3u, [&] { u32 x = 0; for (int i = 0; i < 4; i++) x = x << 8 | *theirs((a & ~3u) + i); return x; }(), r32(a & ~3u)); why = t; }
                if (!why.empty()) { bad++; printf("row %d shape %d (material %08X shape %08X flags %X other %d call %d)%s, %s: %s\n", row, n, mat, shape, flags, other != 0, call != 0, trace.c_str(), where, why.c_str()); }
                R.gw.clear(); s_out.clear(); s_wrote.clear(); return why.empty(); };
            auto run = [&](u32 pc, u32 to) { while (pc != to) { if (steps++ > 4000000000ll) throw Bad{"no end"}; s_pc = pc; const u32 w = game::be32(&L.mem[pc - game::MEM1]); if (w == 0x44000002u || (w & 0xFC0007FEu) == 0x7C000124u) pc += 4; else if ((w & 0xFC0007FEu) == 0x7C0000A6u) { R.g.r[w >> 21 & 31] = 0x8000; pc += 4; } else pc = R.guest(pc); } };
            auto follow = [&] { for (auto& w : R.gw) if (w.a >> 8 != 0xCC0080) for (int i = 0; i < w.n; i++) *mem(w.a + i) = *theirs(w.a + i); R.gw.clear(); };
            for (int i = 0; i < 32; i++) R.g.r[i] = 0x1000 + i; R.g.r[1] = STACK - 0x1000; R.g.r[2] = game::SDA2; R.g.r[13] = game::SDA; R.g.r[25] = box; R.g.r[26] = box + 4; R.g.r[27] = R.g.r[28] = 0; R.g.r[29] = flags; R.g.r[30] = other; R.g.r[31] = call; R.g.cr = 0; calls++;
            try {
                int k = 0; bool good = true;
                while (good && k < 3) {
                    u32 way = (k == 0 ? fast_material : k == 1 ? fast_colours : fast_shape)(box, box + 4, 0, 0, flags, other, call, STACK - 0x1000); if (!way) { string y = ""; const u32 g_ = r32(gx + 1532); if (g_ & ~1u) y = "graphics library has more to say"; else if (k == 1 || k == 0) y = "other"; else y = "other"; ways[string("no ") + "ABC"[k] + ": " + y]++; } const string name = "ABC"[k] + to_string(way); ways[name]++; trace += " " + name; const u32 next = k < 2 ? PIECE[k + 1] : TO[4];
                    if (!way) { if (!s_wrote.empty() || !s_out.empty()) { bad++; printf("row %d: %s has written something\n", row, name.c_str()); break; } if (call && k == 0) { if (!mat) { k = 2; continue; } run(PIECE[0], TO[1]); follow(); k = 1; continue; } run(PIECE[k], next); follow(); k++; continue; }
                    run(PIECE[k], TO[way]); good = check(name.c_str());
                    if (way == 1) k = 1; else if (way == 2) { run(TO[2], TO[3]); follow(); k = 2; } else if (way == 3) k = 2; else if (way == 4) k = 3; else k = 1;
                }
                if (!good) break;
            } catch (Bad& e) { bad++; printf("row %d shape %d:%s %s\n", row, n, trace.c_str(), e.s.c_str()); break; } catch (Out&) { printf("row %d shape %d:%s the game touches something we do not have (%08X, %08X)\n", row, n, trace.c_str(), R.last, s_pc); bad++; break; }
        }
    }
    for (auto& w : ways) printf("%s: %ld\n", w.first.c_str(), w.second); printf("%ld shapes, %lld instructions of the game's (%lld each): %d differ\n", calls, steps, steps / (calls ? calls : 1), bad); return bad != 0;
}
