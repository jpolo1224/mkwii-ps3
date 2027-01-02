// When the game begins its next picture.
#include "ps3_runtime.h"
#include "pace.h"
#include <cstdio>
#include <unistd.h>

// The game counts the screen's refreshes and begins a picture once as many have passed as one is to last: one, or two with three or
// four players. But it always waits for one more refresh, even if the picture is late already (EGG::AsyncDisplay::beginFrame). So
// one that takes 34 ms instead of 33 lasts 50, and as every picture moves the game on by the same step, the race runs in slow motion.
// Here a late picture is followed by the next at once. With three or four players the time lost is made up for as well, two refreshes at the most.
namespace {
constexpr uint32_t REFRESHES = 8, BEGUN = 104, COUNT = 108;   // in the game's AsyncDisplay
constexpr uint32_t WOKEN = 0x8020FDB0u;                       // behind the wait, where it looks whether that was enough
uint32_t s_owed, s_fields = 1, s_begun, s_late; int s_way = -1;
}
unsigned g_pace_slower = 0;
// debug/pace.txt, for comparing: 0 as the game does it, 1 without leaving pictures out, 2 as it is without the file
int pace_way() {
    if (s_way < 0) { s_way = 2; if (FILE* f = std::fopen("/dev_hdd0/game/" PS3_ID "/USRDIR/debug/pace.txt", "r")) { if (std::fscanf(f, "%d", &s_way) != 1 || s_way < 0) s_way = 2; std::fclose(f); ps3_log("[pace] way %d, as asked\n", s_way); } }
    return s_way;
}
uint32_t pace_fields() { return s_fields; }
void pace_counts(uint32_t* begun, uint32_t* late) { *begun = s_begun; *late = s_late; }

GAME_FUNCTION(0x8020FD84, BeginFrame) {
    if (g_pace_slower && s_fields == 2) {   // in pieces, and the game takes its interrupts in between, as it would at work
        static uint32_t left, who, back; if (!left) { left = g_pace_slower / 20 + 1; who = c.gpr[3]; back = c.lr; }
        if (--left) { usleep(2000); c.gpr[3] = 1; c.lr = host_place(0x8020FD84u); c.pc = 0x801A6534u; return true; }
        c.gpr[3] = who; c.lr = back;
    }
    const uint32_t d = c.gpr[3], passed = at(d + COUNT) - at(d + BEGUN), wanted = at<uint8_t>(d + REFRESHES), sp = c.gpr[1] - 32;
    at(sp) = c.gpr[1]; at(sp + 36) = c.lr; at(sp + 28) = c.gpr[31]; at(sp + 24) = c.gpr[30];   // as the game's own begins
    c.gpr[1] = sp; c.gpr[31] = d; c.gpr[30] = passed; c.pc = WOKEN;
    s_begun++; s_fields = wanted; if (passed > wanted) s_late++;
    if (!pace_way()) { c.pc = WOKEN - 8; return true; }
    uint32_t sooner = 0;
    if (wanted != 2) s_owed = 0;
    else if (passed > wanted) { s_owed += passed - wanted; if (s_owed > 2) s_owed = 2; }
    else if (passed < wanted && s_owed) { s_owed--; sooner = 1; }
    c.gpr[30] = passed + sooner - 1;   // it adds one and waits while that is too few
    return true;
}
