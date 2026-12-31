// modules_test <disc folder of NSMB Wii>: our module loader on four modules that an older, proven one can load too.
#define game old
#include "../../../nsmbw-ps3/ps3/src/game_image.cpp"
#undef game
#include "../../ps3/src/game_image.cpp"
#include <cstdio>
#include <string>
#include <vector>
typedef std::vector<uint8_t> B;
static B rd(const std::string& p) { B b; FILE* f = fopen(p.c_str(), "rb"); if (!f) { printf("no %s\n", p.c_str()); exit(1); } fseek(f, 0, 2); b.resize(ftell(f)); rewind(f); fread(b.data(), 1, b.size(), f); fclose(f); return b; }
int main(int, char** v) {
    std::string d = v[1]; B dol = rd(d + "/sys/main.dol"), rel[4]; const uint8_t* p[4]; size_t n[4]; int bad = 0;
    for (int i = 0; i < 4; i++) { B z = rd(d + "/files/rels/" + old::modules[i].name + ".rel.LZ"); rel[i].resize(old::lz_size(z.data(), z.size())); if (!old::lz_unpack(z.data(), z.size(), rel[i].data(), rel[i].size())) return 1; p[i] = rel[i].data(); n[i] = rel[i].size(); }
    B a(old::IMAGE_END - old::MEM1), b(game::IMAGE_END - game::MEM1); old::Image x; x.mem = a.data(); game::Image y; y.mem = b.data();
    if (!old::load_dol(x, dol.data(), dol.size()) || !old::load_modules(x, p, n) || !game::load_dol(y, dol.data(), dol.size())) return puts("cannot load"), 1;
    game::Module m[4];
    for (int i = 0; i < 4; i++) if (!game::describe(m[i], old::modules[i].name, p[i], n[i])) return puts("describe"), 1;
    game::Module far[4]; memcpy(far, m, sizeof m); if (!game::give_homes(far, 4)) return puts("homes"), 1;
    // as far out as the last modules lie, so that branches to the start of main.dol have to go round
    for (auto& e : far) { const uint32_t by = 0xA00000; e.image += by; e.bss += by; for (uint32_t& q : e.at) if (q) q += by; }
    // 1: at the places the other loader uses, in every order, the bytes are the same
    for (int i = 0; i < 4; i++) { const uint32_t base = old::modules[i].base, al = game::be32(p[i] + 0x44); m[i].image = base; m[i].bss = (base + game::be32(p[i] + 0x28) + al - 1) & ~(al - 1); for (uint32_t k = 1; k < m[i].sections; k++) if (m[i].at[k]) m[i].at[k] = m[i].at[k] == 2 ? m[i].bss : base + m[i].at[k]; }
    for (int o = 0; o < 4; o++) for (int i = 0; i < 4; i++) if (!game::link(y, m, 4, m[(i + o) % 4], {p[(i + o) % 4], n[(i + o) % 4]})) return printf("%s\n", y.error), 1;
    size_t looked = 0;
    for (int i = 0; i < 4; i++) for (uint32_t k = 1; k < m[i].sections; k++) if (m[i].at[k]) { const uint32_t at = (m[i].at[k] & ~1u) - game::MEM1, s = game::be32(p[i] + game::be32(p[i] + 0x10) + 8 * k + 4); looked += s; if (memcmp(&a[at], &b[at], s)) { bad++; printf("%s section %u differs\n", m[i].name, k); } }
    printf("same places: %zu bytes of sections compared, %d differ\n", looked, bad);
    // 2: at their homes, far away: every branch and address leads to the same thing as before
    B c(b.size()); game::Image z; z.mem = c.data(); game::load_dol(z, dol.data(), dol.size());
    for (int i = 0; i < 4; i++) if (!game::link(z, far, 4, far[i], {p[i], n[i]})) return printf("%s\n", z.error), 1;
    auto move = [&](uint32_t t) { for (int i = 0; i < 4; i++) for (uint32_t k = 1; k < m[i].sections; k++) if (m[i].at[k]) { const uint32_t f = m[i].at[k] & ~1u, s = game::be32(p[i] + game::be32(p[i] + 0x10) + 8 * k + 4); if (t >= f && t < f + s) return t - f + (game::find(far, 4, m[i].id)->at[k] & ~1u); } return t; };
    size_t branches = 0, gone_round = 0, wrong = 0, words = 0;
    for (int i = 0; i < 4; i++) for (uint32_t k = 1; k < m[i].sections; k++) if (m[i].at[k] && (m[i].at[k] & ~1u) != m[i].bss) {
        const uint32_t f = m[i].at[k] & ~1u, h = game::find(far, 4, m[i].id)->at[k] & ~1u, s = game::be32(p[i] + game::be32(p[i] + 0x10) + 8 * k + 4);
        for (uint32_t q = 0; q + 4 <= s; q += 4) { const uint32_t w1 = game::be32(&b[f - game::MEM1 + q]), w2 = game::be32(&c[h - game::MEM1 + q]); words++;
            if (m[i].at[k] & 1 && w1 >> 26 == 18) { const uint32_t t1 = game::branch(f + q, w1), t2 = game::branch(h + q, w2); branches++; gone_round += t2 > h + q + 0x2000000 || t2 + 0x2000000 < h + q; if (t2 != move(t1) || (w1 & 3) != (w2 & 3)) wrong++; }
            else if (w1 != w2 && !(m[i].at[k] & 1) && w2 != move(w1)) wrong++; } }
    printf("homes: %zu words, %zu branches, %zu of them further than a branch reaches, %zu wrong\n", words, branches, gone_round, wrong);
    // 3: damaged files are refused, not followed
    int refused = 0; unsigned r = 1; for (int i = 0; i < 4000; i++) { B t = rel[1]; for (int j = 0; j < 4; j++) { r = r * 1103515245 + 12345; const size_t at = j ? game::be32(p[1] + 0x28) + (r >> 8) % (t.size() - game::be32(p[1] + 0x28)) : (r >> 8) % 0x4C; t[at] ^= r >> 24 | 1; } game::Module q; refused += !game::describe(q, "x", t.data(), t.size()) || !game::link(z, far, 4, far[1], {t.data(), t.size()}); }
    printf("damaged files: %d of 4000 refused, none crashed\n", refused);
    return bad || wrong;
}
