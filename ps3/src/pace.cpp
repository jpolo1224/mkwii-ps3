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
uint32_t s_owed, s_fields = 1, s_begun, s_out; int s_way = -1; bool s_turns;
struct { uint64_t at, time, steps, lasts[5]; } s_seen;   // since the last report, without what lasted half a second or more
}
unsigned g_pace_slower = 0;
// debug/pace.txt, for comparing: 0 as the game does it, 1 without leaving pictures out, 2 as it is without the file, 3 each in turn, ten seconds long, and after each round the game gets 3 ms slower (slower.txt)
int pace_way() {
    if (s_way < 0) { s_way = 2; if (FILE* f = std::fopen("/dev_hdd0/game/" PS3_ID "/USRDIR/debug/pace.txt", "r")) { if (std::fscanf(f, "%d", &s_way) != 1 || s_way < 0) s_way = 2; std::fclose(f); if (s_way == 3) { s_turns = true; s_way = 0; } ps3_log("[pace] way %d, as asked\n", s_way); } }
    return s_way;
}
uint32_t pace_fields() { return s_fields; }
void pace_report() {
    const auto q = s_seen; const uint64_t at = s_seen.at; s_seen = {}; s_seen.at = at;
    if (q.steps && q.time) ps3_log("[pace] way %d, %u tenths of a ms slower: the game at %.0f%% of its speed, %.1f ms a step of %u refreshes; steps that lasted 1, 2, 3, 4 and more: %u %u %u %u %u\n", s_way, g_pace_slower, double(q.steps) * 100.0 * 1001.0 / 60000.0 * double(TICKS) / double(q.time),
        double(q.time) / 79800.0 / double(s_begun - s_out), unsigned(s_fields), unsigned(q.lasts[0]), unsigned(q.lasts[1]), unsigned(q.lasts[2]), unsigned(q.lasts[3]), unsigned(q.lasts[4]));
    s_begun = s_out = 0; if (s_turns && s_fields == 2) { s_way = (s_way + 1) % 3; if (!s_way) g_pace_slower += 30; }
}

GAME_FUNCTION(0x8020FD84, BeginFrame) {
    if (g_pace_slower && s_fields == 2) {   // in pieces, and the game takes its interrupts in between, as it would at work
        static uint32_t left, who, back; if (!left) { left = g_pace_slower / 20 + 1; who = c.gpr[3]; back = c.lr; }
        if (--left) { usleep(2000); c.gpr[3] = 1; c.lr = host_place(0x8020FD84u); c.pc = 0x801A6534u; return true; }
        c.gpr[3] = who; c.lr = back;
    }
    const uint32_t d = c.gpr[3], passed = at(d + COUNT) - at(d + BEGUN), wanted = at<uint8_t>(d + REFRESHES), sp = c.gpr[1] - 32;
    at(sp) = c.gpr[1]; at(sp + 36) = c.lr; at(sp + 28) = c.gpr[31]; at(sp + 24) = c.gpr[30];   // as the game's own begins
    c.gpr[1] = sp; c.gpr[31] = d; c.gpr[30] = passed; c.pc = WOKEN;
    {   const uint64_t t = ticks(), took = t - s_seen.at; s_seen.at = t; s_begun++;
        if (took > TICKS / 2 || wanted > 2) s_out++;
        else { s_seen.time += took; s_seen.steps += wanted; const uint64_t n = (took + TICKS / 120) * 60 / TICKS; s_seen.lasts[n < 1 ? 0 : n > 5 ? 4 : n - 1]++; } }
    s_fields = wanted;
    if (!pace_way()) { c.pc = WOKEN - 8; return true; }
    uint32_t sooner = 0;
    if (wanted != 2) s_owed = 0;
    else if (passed > wanted) { s_owed += passed - wanted; if (s_owed > 2) s_owed = 2; }
    else if (passed < wanted && s_owed) { s_owed--; sooner = 1; }
    c.gpr[30] = passed + sooner - 1;   // it adds one and waits while that is too few
    return true;
}
