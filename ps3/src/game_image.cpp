#include "game_image.h"
#include <algorithm>
#include <cstring>

namespace game {
static bool inside(uint32_t a, uint32_t n) { return a >= MEM1 && a <= IMAGE_END && n <= IMAGE_END - a; }

bool load_dol(Image& im, const uint8_t* d, size_t n) {
    if (n < 0x100) { im.error = "main.dol is too short"; return false; }
    uint32_t bss = be32(d + 0xD8), len = be32(d + 0xDC);
    if (!inside(bss, len)) { im.error = "main.dol: bad bss"; return false; }
    memset(im.mem + (bss - MEM1), 0, len); im.bss[im.bsses++] = {bss, bss + len};
    for (int i = 0; i < 18; i++) {
        uint32_t o = be32(d + 4 * i), a = be32(d + 0x48 + 4 * i), s = be32(d + 0x90 + 4 * i);
        if (!s) continue;
        if (o > n || s > n - o || !inside(a, s)) { im.error = "main.dol: bad section"; return false; }
        memcpy(im.mem + (a - MEM1), d + o, s);
        if (i < 7) im.code[im.codes++] = {a, a + s};
    }
    return true;
}

uint32_t file_sum(const uint8_t* p, uint32_t fixed) {  // the file behind its header, whose fields the game changes
    uint32_t a = 0x9E3779B9u, b = fixed;
    for (uint32_t i = 0x4C; i + 4 <= fixed; i += 4) { a = (a ^ be32(p + i)) * 0x01000193u; a ^= a >> 15; b += a; b = b << 5 | b >> 27; }
    return a ^ b;
}

bool describe(Module& m, const char* name, const uint8_t* r, size_t n) {
    m = Module{}; strncpy(m.name, name, sizeof m.name - 1);
    if (n < 0x4C || be32(r + 0x1C) < 3) return false;
    m.id = be32(r); m.sections = be32(r + 0xC); m.bss_size = be32(r + 0x20); m.fixed = be32(r + 0x48);
    const uint32_t t = be32(r + 0x10);
    if (!m.id || !m.sections || m.sections > sizeof m.at / 4 || m.fixed > n || m.fixed < 0x4C || t > n || m.sections * 8 > n - t) return false;
    for (uint32_t i = 1; i < m.sections; i++) {
        const uint32_t o = be32(r + t + 8 * i), s = be32(r + t + 8 * i + 4);
        if (!s) continue;
        if (o & ~1u) { if ((o & ~1u) > m.fixed || s > m.fixed - (o & ~1u)) return false; m.at[i] = o; }
        else { if (s != m.bss_size) return false; m.at[i] = 2; }  // the empty one
    }
    m.sum = file_sum(r, m.fixed); return true;
}

bool give_homes(Module* m, int count) {
    std::sort(m, m + count, [](const Module& a, const Module& b) { return a.id != b.id ? a.id < b.id : strcmp(a.name, b.name) < 0; });
    uint32_t next = HOMES;
    for (int i = 0; i < count; i++) {
        if (i && m[i].id == m[i - 1].id && m[i].sum == m[i - 1].sum) return false;  // a pack's stages may share a number: the sum tells them apart
        for (auto& s : STAYS) if (!strcmp(s.name, m[i].name)) { m[i].stays = true; m[i].image = s.image; m[i].bss = s.bss; if (m[i].fixed > s.bss - s.image) return false; }
        if (!m[i].stays) {
            m[i].image = next; m[i].bss = (next + m[i].fixed + 31) & ~31u; next = (m[i].bss + m[i].bss_size + 31) & ~31u;
            if (next > IMAGE_END) return false;
        }
        for (uint32_t k = 1; k < m[i].sections; k++) if (m[i].at[k]) m[i].at[k] = m[i].at[k] == 2 ? m[i].bss : m[i].image + m[i].at[k];
    }
    return true;
}

const Module* find(const Module* all, int count, uint32_t id, uint32_t sum) {
    int a = 0, b = count;
    while (a < b) { const int k = (a + b) / 2; if (all[k].id < id) a = k + 1; else b = k; }
    for (; a < count && all[a].id == id; a++) if (!sum || all[a].sum == sum) return &all[a];
    return nullptr;
}

bool link(Image& im, const Module* all, int count, const Module& m, File f) {
    auto fits = [&](uint32_t at, uint32_t n) { return !f.size || (at <= f.size && n <= f.size - at); };
    // the game may hold a module's tables apart from it: their places count from the module's beginning, below it too
    auto from_file = [&](uint32_t at) { return f.size ? f.at + at : reinterpret_cast<const uint8_t*>(uintptr_t(uint32_t(uintptr_t(f.at)) + at)); };
    auto bad = [&](const char* why) { im.error = why; return false; };
    if (!inside(m.image, m.fixed) || !inside(m.bss, m.bss_size) || !fits(0, m.fixed)) return bad("bad module");
    uint8_t* home = im.mem + (m.image - MEM1);
    if (home != f.at) memcpy(home, f.at, m.fixed);
    if (m.bss_size) { memset(im.mem + (m.bss - MEM1), 0, m.bss_size); }
    const uint32_t imp = be32(f.at + 0x28), imps = be32(f.at + 0x2C);
    for (uint32_t k = 0; k + 8 <= imps; k += 8) {
        if (!fits(imp + k, 8)) return bad("bad module");
        const uint32_t id = be32(from_file(imp + k)); uint32_t p = be32(from_file(imp + k + 4)), at = 0;
        const Module* from = id == m.id ? &m : id ? find(all, count, id) : nullptr;
        if (id && !from) return bad("a module needs an unknown one");
        for (;; p += 8) {
            if (!fits(p, 8)) return bad("bad relocations");
            const uint8_t* r = from_file(p); const uint32_t type = r[2], sec = r[3], add = be32(r + 4); at += be16(r);
            if (type == 203) break;
            if (type == 201 || type == 0) continue;
            if (type == 202) { if (sec >= m.sections || !m.at[sec]) return bad("bad relocation section"); at = m.at[sec] & ~1u; continue; }
            uint32_t target = add;
            if (from) { if (sec >= from->sections || !from->at[sec]) return bad("bad relocation target"); target += from->at[sec] & ~1u; }
            if (!inside(at, 4)) return bad("bad relocation address");
            uint8_t* w = im.mem + (at - MEM1);
            switch (type) {
                case 1: put32(w, target); if (im.pointer) im.pointer(im.user, at, target); break;
                case 4: put16(w, target); break;
                case 5: put16(w, target >> 16); break;
                case 6: put16(w, (target + 0x8000) >> 16); if (im.pointer) im.pointer(im.user, at & ~3u, target); break;
                case 10: put32(w, (be32(w) & 0xFC000003u) | ((target - at) & 0x03FFFFFCu)); break;  // see branch()
                case 11: if (target - at + 0x8000u > 0xFFFFu) return bad("a short branch that leads too far"); put32(w, (be32(w) & 0xFFFF0003u) | ((target - at) & 0xFFFCu)); break;
                default: return bad("unknown relocation");
            }
        }
    }
    return true;
}
}
