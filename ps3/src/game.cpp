// Parts of the game that only make sense on a Wii.
#include "ps3_runtime.h"
#include <cstring>
// The Wii's processor can turn half of its cache into memory (game_image.h: LOCKED_CACHE). Here that is memory like any other, and
// what would be carried there and back in the background is copied at once. Blocks have 32 bytes, and none means 128.
GAME_FUNCTION(0x801A16C8, LCEnable) { (void)c; return false; }
GAME_FUNCTION(0x801A17CC, LCDisable) { (void)c; return false; }
static bool blocks(CpuContext& c) { const uint32_t n = c.gpr[5] & 0x7F; std::memmove(ram(cached(c.gpr[3])), ram(cached(c.gpr[4])), 32 * (n ? n : 128)); return false; }
GAME_FUNCTION(0x801A17F4, LCLoadBlocks) { return blocks(c); }
GAME_FUNCTION(0x801A1818, LCStoreBlocks) { return blocks(c); }
// The film player looks here first whether that memory is switched on
GAME_FUNCTION(0x8012E590, PPCMfhid2) { c.gpr[3] = 0xB0000000u; return false; }
