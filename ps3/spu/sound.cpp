// The sound chip on an SPU of its own: takes the game's lists of commands one after the other out of main memory and does what
// they say (../src/ax.cpp). The game's side: ../src/dsp.cpp.
#define AX_SPU
#include "../src/ax.cpp"
#include "../src/ax_chip.h"

namespace {
uint32_t s_chip, s_theirs[32] __attribute__((aligned(128))), s_word[4] __attribute__((aligned(16)));
AxJob s_jobs[AX_ROOM] __attribute__((aligned(128)));
AxChip s_mine;  // of this only what the SPU says is used
void see() { mfc_getb(s_theirs, s_chip, 128, TAG, 0, 0); arrived(); }
void tell() { mfc_putb(&s_mine.done, s_chip + 128, 128, TAG, 0, 0); arrived(); }
// Something for the game to look at: it looks at its next turn, and is woken when it has nothing to do
void raise() {
    const uint32_t pend = s_theirs[1], asleep = s_theirs[2];
    s_word[pend >> 2 & 3] = 1; mfc_putb(&s_word[pend >> 2 & 3], pend, 4, TAG, 0, 0); mfc_sync(TAG); mfc_getb(s_word, asleep & ~15u, 16, TAG, 0, 0); arrived();
    if (s_word[asleep >> 2 & 3]) { spu_writech(SPU_WrOutMbox, 0); spu_writech(SPU_WrOutIntrMbox, 64u << 24); }
}
}
void ax_odd(uint32_t command) { s_mine.odd = command | 0x10000; }

int main(uint64_t chip, uint64_t, uint64_t, uint64_t) {
    s_chip = uint32_t(chip); spu_write_decrementer(~0u); see(); s_mine.eight = ax_begin(); s_mine.ready = AX_READY; tell();
    for (uint32_t idle = spu_read_decrementer();;) {
        see();
        if (s_theirs[0] == s_mine.done) {
            if (idle - spu_read_decrementer() < 1600) continue;  // 20 us
            // The game's side stores a job, then reads the number of our sleep: one of the two always sees the other.
            s_mine.sleeps++; tell(); mfc_sync(TAG); arrived(); see();
            if (s_theirs[0] == s_mine.done) (void)spu_read_signal1();
            idle = spu_read_decrementer(); continue;
        }
        const uint32_t from = spu_read_decrementer(); mfc_getb(s_jobs, s_chip + 256, sizeof s_jobs, TAG, 0, 0); arrived();
        const AxJob j = s_jobs[s_mine.done % AX_ROOM]; s_mine.voices += ax_run(j.list, j.bytes); arrived(); s_goingAt = 0;
        s_mine.done++; s_mine.ticks += from - spu_read_decrementer(); tell(); raise(); idle = spu_read_decrementer();
    }
}
