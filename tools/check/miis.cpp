// The Miis' numbers, file and pictures, tried on a computer: miis <RFLRes01.arc> <main.dol's six Miis or -> <picture.ppm>
#include "../../ps3/src/miis.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define SURE(x) do { if (!(x)) { printf("wrong, line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(int n, char** a) {
    const uint8_t mac[6] = {0, 0x1b, 0x7a, 1, 2, 3}; Mii m = mii_new(700000000, mac); SURE(mii_ok(m) && mii_name(m) == "Mii");
    for (int f = 0; f < MI_COUNT; f++) for (int v = 0; v <= MII_FIELD[f].most; v++) { Mii k = m; mii_set(k, f, v); SURE(mii_get(k, f) == v); for (int o = 0; o < MI_COUNT; o++) SURE(o == f || mii_get(k, o) == mii_get(m, o)); }
    std::vector<uint8_t> f = mii_empty_file(); SURE(mii_file_ok(f)); SURE(mii_add(f, m) == 0 && mii_add(f, m) == -2); SURE(!mii_file_ok(f)); mii_seal(f); SURE(mii_file_ok(f));
    for (int i = 1; i < 100; i++) SURE(mii_add(f, mii_new(700000000 + 4 * i, mac)) == i); SURE(mii_add(f, mii_new(1, mac)) == -1);
    printf("numbers and file: right\n"); if (n < 4) return 0; SURE(mii_draw_start(a[1]));
    std::vector<Mii> all; if (FILE* d = fopen(a[2], "rb")) { Mii k; while (fread(k.b, MII, 1, d) == 1) all.push_back(k); fclose(d); }
    for (const Mii& k : all) printf("%s ok %d\n", mii_name(k).c_str(), mii_ok(k));
    srand(5); while (all.size() < 24) { Mii k = m; for (int x = MI_COLOR; x < MI_COUNT; x++) if (x != MI_FAVORITE && x != MI_NOMINGLE) if (all.size() > 12 || (x >= MI_FACE && x <= MI_BROW) || x == MI_EYE || x == MI_NOSE || x == MI_LIP) mii_set(k, x, rand() % (MII_FIELD[x].most + 1)); all.push_back(k); }
    constexpr int S = 200, W = 8, H = 3; std::vector<uint8_t> out(size_t(S * S * W * H * 3), 200), one(S * S * 4);
    for (int i = 0; i < W * H; i++) { mii_draw(all[size_t(i)], S, i == 7 ? .6f : 0, one.data()); for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) for (int c = 0; c < 3; c++) { const uint8_t* q = &one[size_t(4 * (y * S + x))]; uint8_t& o = out[size_t(((i / W * S + y) * W * S + i % W * S + x) * 3 + c)]; o = uint8_t((q[c] * q[3] + o * (255 - q[3])) / 255); } }
    if (FILE* p = fopen(a[3], "wb")) { fprintf(p, "P6 %d %d 255\n", S * W, S * H); fwrite(out.data(), 1, out.size(), p); fclose(p); }
}
