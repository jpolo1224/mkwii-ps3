// The game's modules. The code of all 126 is in the program already, converted for the place each has of its own
// (game_image.h). When the game links one, it is put together in that place from the file the game has just read, and the
// header in the game's own buffer is left as a Wii leaves it, so that the game can look into it and let it go again.
#include "game_image.h"
#include "ps3_runtime.h"
#include <cstring>

namespace {
constexpr uint32_t FIRST = 0x800030C8u, LAST = 0x800030CCu;  // the system's list of linked modules

bool link_module(uint32_t mod, uint32_t bss) {
    int count; const game::Module *all = ps3_modules(&count), *m = at(mod + 0x1C) < 3 ? nullptr : game::find(all, count, at(mod), game::file_sum(ram(mod), at(mod + 0x48)));
    if (!m) { ps3_log("[module] %u at %08x is not one of the disc's\n", unsigned(at(mod)), unsigned(mod)); return false; }
    if (m->stays && (mod != m->image || bss != m->bss)) { ps3_log("[module] %s is at %08x and %08x, not at %08x and %08x\n", m->name, unsigned(mod), unsigned(bss), unsigned(m->image), unsigned(m->bss)); return false; }
    game::Image im{}; im.mem = ram(game::MEM1);
    if (!game::link(im, all, count, *m, {ram(mod), 0})) { ps3_log("[module] %s: %s\n", m->name, im.error); return false; }
    ps3_fill_places(m->image, m->bss);
    if (pack_code_came) pack_code_came();
    if (pack_module_came) for (uint32_t i = 1; i < m->sections; i++) if (m->at[i] & 1) {
        uint32_t end = m->image + m->fixed; for (uint32_t k = 1; k < m->sections; k++) if ((m->at[k] & ~1u) > m->at[i] && (m->at[k] & ~1u) < end) end = m->at[k] & ~1u;
        pack_module_came(m->name, m->at[i] & ~1u, end); break; }

    // the header, as a Wii's system leaves it
    const uint32_t last = at(LAST), table = mod + at(mod + 0x10);
    at(mod + 4) = 0; at(mod + 8) = last; at(last ? last + 4 : FIRST) = mod; at(LAST) = mod;
    at(mod + 0x10) = table; at(mod + 0x24) += mod; at(mod + 0x28) += mod; at(mod + 0x48) += mod;
    at(mod + 0x2C) = 0;  // nothing left to connect: it is done, and for good, since no module ever moves
    uint8_t empty = 0;
    for (uint32_t i = 1; i < m->sections; i++) if (m->at[i]) { if (!(at(table + 8 * i) & ~1u)) empty = uint8_t(i); at(table + 8 * i) = m->at[i]; }
    at<uint8_t>(mod + 0x33) = empty;
    for (uint32_t k = 0; k < 3; k++) if (const uint8_t s = at<uint8_t>(mod + 0x30 + k)) at(mod + 0x34 + 4 * k) += m->at[s] & ~1u;
    ps3_log("[module] %s at %08x\n", m->name, unsigned(m->image));
    return true;
}
}
GAME_FUNCTION(0x801A723C, LinkModule) { c.gpr[3] = link_module(c.gpr[3], c.gpr[4]); return false; }
