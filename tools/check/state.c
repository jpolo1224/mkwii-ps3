/* The pixel registers after many made-up writes, step by step: state.sh compares two versions of the code */
#include "gx_state.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
extern u32 g_bp_generation;
static unsigned long long s = 9; static u32 rnd(u32 n) { s = s * 6364136223846793005ull + 1442695040888963407ull; return (u32)(s >> 33) % n; }
#ifdef TEV_LAST     /* as the reader hands them over */
extern GXState g_gx_state; void gx_new_bp(u32 word);
#define g g_gx_state
#define LOAD(r, v) gx_new_bp((u32)(r) << 24 | ((v) & 0xFFFFFF))
#else
static GXState g;
#define LOAD(r, v) gx_state_load_bp(&g, r, v)
#endif
int main(int c, char **v) {
    static const u8 regs[] = {0x00, 0x40, 0x41, 0x43, 0xF3, 0xC0, 0xC1, 0xF6, 0x28, 0xE0, 0xE1, 0xE2, 0xE3, 0xE0, 0xE1, 0xE6, 0x80, 0x94, 0xC2, 0xC5, 0xD8, 0xDF, 0x10, 0x25, 0x59, 0x88, 0xA0, 0xAB, 0x42, 0xEE, 0xF1};
    const int n = atoi(v[1]); int i, k; gx_state_init(&g, NULL);
    for (i = 0; i < n; i++) {
        unsigned long long h = 0; BPState b; const u8 r = regs[rnd(sizeof regs)];
        if (rnd(3) == 0) LOAD(0xFE, rnd(4) ? 1u << rnd(24) | 7u : 0xFFFFFF);
        if (rnd(9)) LOAD(r, (rnd(3) | rnd(2) << 12 | rnd(2) << 21) | (r >= 0xE0 && r < 0xE8 ? rnd(2) << 23 : 0));
        b = g.bp; memset(b.raw + 0xE0, 0, 32);
#ifdef TEV_LAST
        memset(b.tev_last, 0, sizeof b.tev_last);
#endif
        for (k = 0; k < (int)(offsetof(BPState, tlut_mem) < sizeof b ? sizeof b.raw : sizeof b.raw); k++) h = (h ^ ((u8 *)b.raw)[k]) * 1099511628211ull;
        for (k = 0; k < (int)sizeof b.tev_reg; k++) h = (h ^ ((u8 *)b.tev_reg)[k]) * 1099511628211ull;
        for (k = 0; k < (int)sizeof b.tev_konst; k++) h = (h ^ ((u8 *)b.tev_konst)[k]) * 1099511628211ull;
        for (k = 0; k < (int)sizeof b.blend; k++) h = (h ^ ((u8 *)&b.blend)[k]) * 1099511628211ull;
        for (k = 0; k < (int)sizeof b.genmode; k++) h = (h ^ ((u8 *)&b.genmode)[k]) * 1099511628211ull;
        for (k = 0; k < (int)sizeof b.zmode; k++) h = (h ^ ((u8 *)&b.zmode)[k]) * 1099511628211ull;
        for (k = 0; k < (int)sizeof b.tev; k++) h = (h ^ ((u8 *)b.tev)[k]) * 1099511628211ull;
        printf("%016llx\n", h);
    }
    fprintf(stderr, "%u changes in %d writes\n", g_bp_generation, n); return 0;
}
