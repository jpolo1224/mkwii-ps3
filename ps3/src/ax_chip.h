// The two lists between the game's side of the sound chip (dsp.cpp) and the SPU it runs on (../spu/sound.cpp)
#pragma once
#include <stdint.h>
enum { AX_ROOM = 16, AX_READY = 0x50554421 };
struct AxJob { uint32_t list, bytes; };
struct AxChip {
    uint32_t head, pend, asleep, pad0[29];      // the game's side writes these. pend, asleep: where the game keeps "something waits" and "nothing to do"
    uint32_t done, sleeps, ready, odd, voices, ticks, eight, pad1[25];  // the SPU these. odd: a command it does not know; ticks: of 79.8 MHz
    AxJob jobs[AX_ROOM];
} __attribute__((aligned(128)));
