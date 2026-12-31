// The sound chip as the game's library sees it: a program is loaded into it by mail, says that it is ready, and works
// through a list of commands for every 3 ms of sound. That (ax.cpp) is done by an SPU of its own (../spu/sound.cpp), or right
// here when there is none (debug/nosoundspu.txt). debug/soundtest.txt: by both, one after the other, and compared.
#include "ps3_runtime.h"
#include "ax_chip.h"
#include <cstdio>
#include <cstring>
#include <deque>
#include <unistd.h>
#include <vector>
#include <pthread.h>
#include <sys/spu.h>
#include <sys/event_queue.h>
#include <sys/thread.h>

uint32_t ax_run(uint32_t list, uint32_t bytes); bool ax_begin(); extern void (*ax_touch)(uint32_t, uint32_t);  // ax.cpp
void kernel_ring(); uint32_t* kernel_asleep();
namespace {
AxChip s_chip __attribute__((aligned(128))); bool s_spu, s_test; uint32_t s_answered, s_woken; sys_spu_thread_t s_thread; sys_event_queue_t s_events; u32 s_group;
inline volatile uint32_t& now(uint32_t& w) { return w; }
bool asked(const char* name) { if (FILE* f = std::fopen(name, "r")) { std::fclose(f); return true; } return false; }
void* listen(void*) {  // the chip is through with something while the game had nothing to do
    sys_ppu_thread_t self; sysThreadGetId(&self); sysThreadSetPriority(self, 101);
    for (sys_event_t e;;) { if (sysEventQueueReceive(s_events, &e, 0)) return nullptr; kernel_ring(); }
}
bool begin() {
    if (asked(PS3_USRDIR "/debug/nosoundspu.txt")) return false;
    static uint8_t elf[96 * 1024] __attribute__((aligned(128))); static sysSpuSegment segments[16]; static sysSpuImage image;
    FILE* f = std::fopen(PS3_USRDIR "/sound_spu.elf", "rb"); if (!f) { ps3_log("[sound] no program for an SPU\n"); return false; }
    const size_t n = std::fread(elf, 1, sizeof elf, f); std::fclose(f);
    u32 entry = 0, count = 0; int step = 0, r = 0;
    sysSpuInitialize(6, 0);  // the graphics do the same: whoever comes second is told so
    if (n < 512 || sysSpuElfGetInformation(elf, &entry, &count) || !count || count > 16 || sysSpuElfGetSegments(elf, segments, count)) { ps3_log("[sound] the SPU's program cannot be read\n"); return false; }
    image.type = SPU_IMAGE_TYPE_USER; image.entryPoint = entry; image.segments = u32(uintptr_t(segments)); image.segmentCount = count;
    std::memset(&s_chip, 0, sizeof s_chip); s_chip.pend = PEND; s_chip.asleep = uint32_t(uintptr_t(kernel_asleep())); __asm__ volatile("sync" ::: "memory");
    sysSpuThreadGroupAttribute g; std::memset(&g, 0, sizeof g); static const char name[] = "sound"; g.nsize = sizeof name; g.name = name;
    sysSpuThreadAttribute a; std::memset(&a, 0, sizeof a); a.nsize = sizeof name; a.name = name; a.option = SPU_THREAD_ATTR_NONE;
    sysSpuThreadArgument arg; std::memset(&arg, 0, sizeof arg); arg.arg0 = uint64_t(uintptr_t(&s_chip));
    sys_event_queue_attr_t q; std::memset(&q, 0, sizeof q); q.attr_protocol = SYS_EVENT_QUEUE_PRIO; q.type = SYS_EVENT_QUEUE_PPU; std::memcpy(q.name, "sound", 6);
    r = sysEventQueueCreate(&s_events, &q, SYS_EVENT_QUEUE_KEY_LOCAL, 64);
    if (!r) { step++; r = sysSpuThreadGroupCreate(&s_group, 1, 99, &g); }
    if (!r) { step++; r = sysSpuThreadInitialize(&s_thread, s_group, 0, &image, &a, &arg); }
    if (!r) { step++; r = sysSpuThreadConnectEvent(s_thread, s_events, SPU_THREAD_EVENT_USER, 0); }
    if (!r) { step++; r = sysSpuThreadGroupStart(s_group); }
    pthread_t t; if (!r) { step++; r = pthread_create(&t, nullptr, listen, nullptr); }
    if (r) { ps3_log("[sound] no SPU for it: step %d gave %x\n", step, r); return false; }
    pthread_detach(t);
    for (const uint64_t from = ticks(); now(s_chip.ready) != AX_READY; usleep(500)) if (ticks() - from > TICKS * 20) { ps3_log("[sound] its SPU does not answer\n"); return false; }
    s_test = asked(PS3_USRDIR "/debug/soundtest.txt");
    ps3_log("[sound] mixed on an SPU, eight at a time %s\n", s_chip.eight ? "is the same" : "is not the same: one at a time"); return true;
}
void send(uint32_t list, uint32_t bytes) {
    s_chip.jobs[s_chip.head % AX_ROOM] = {list, bytes}; __asm__ volatile("lwsync" ::: "memory"); now(s_chip.head) = s_chip.head + 1; __asm__ volatile("sync" ::: "memory");
    const uint32_t sleeps = now(s_chip.sleeps); if (sleeps != s_woken) { s_woken = sleeps; sysSpuThreadWriteSignal(s_thread, 0, 1); }
}
void through() { for (const uint64_t from = ticks(); now(s_chip.done) != s_chip.head;) if (ticks() - from > TICKS * 10) ps3_fatal("the sound's SPU does not go on"); __asm__ volatile("lwsync" ::: "memory"); }
// The same list here and there, from the same memory
struct Touched { uint32_t at; std::vector<uint8_t> was, is; }; std::vector<Touched> s_touched;
void test(uint32_t list, uint32_t bytes) {
    static uint32_t lists, wrong; s_touched.clear(); ax_touch = [](uint32_t a, uint32_t n) { s_touched.push_back({a, std::vector<uint8_t>(ram(a), ram(a) + n), {}}); };
    ax_run(list, bytes); ax_touch = nullptr;
    for (auto& t : s_touched) t.is.assign(ram(t.at), ram(t.at) + t.was.size());
    for (size_t i = s_touched.size(); i--;) std::memcpy(ram(s_touched[i].at), s_touched[i].was.data(), s_touched[i].was.size());
    __asm__ volatile("sync" ::: "memory"); send(list, bytes); through(); bool bad = false;
    for (auto& t : s_touched) for (size_t i = 0; i < t.is.size() && !bad; i++) if (t.is[i] != ram(t.at)[i]) { bad = true; if (wrong < 20) ps3_log("[sound] list %u differs at %08x+%x of %x: %02x, on the SPU %02x\n", unsigned(lists), unsigned(t.at), unsigned(i), unsigned(t.is.size()), t.is[i], ram(t.at)[i]); }
    wrong += bad; if (!(++lists % 1000)) ps3_log("[sound] %u lists on both, %u differ\n", unsigned(lists), unsigned(wrong));
}
constexpr uint32_t ROM = 0x8071FEEDu, INIT = 0xDCD10000u, RESUME = 0xDCD10001u, YIELD = 0xDCD10002u;
std::deque<uint32_t> s_out; bool s_loading = true, s_raise, s_program; uint32_t s_expect; uint64_t s_frames;
void say(uint32_t m, bool raise) { s_out.push_back(m); s_raise |= raise; at(PEND) = 1; }
// What the SPU is through with since the last time. Only the game's own thread comes here
void hear() { if (!s_spu) return; const uint32_t done = now(s_chip.done); if (done == s_answered) return; __asm__ volatile("lwsync" ::: "memory"); for (; s_answered != done; s_answered++) say(YIELD, true); }
}
bool dsp_busy() { hear(); return s_spu && s_answered != s_chip.head; }
void dsp_quiet() { if (s_spu) sysSpuThreadGroupTerminate(s_group, 0); }
void dsp_status() {
    static uint32_t jobs, voices, spent; if (!s_spu || s_chip.done == jobs) return; const uint32_t n = s_chip.done - jobs;
    ps3_log("[sound] %u lists, %u voices in each, %u us each on the SPU\n", unsigned(n), unsigned((s_chip.voices - voices) / n), unsigned((s_chip.ticks - spent) * 10ull / 798 / n)); if (s_chip.odd) ps3_log("[sound] a command nobody knows: %x\n", unsigned(s_chip.odd & 0xFFFF)); jobs = s_chip.done; voices = s_chip.voices; spent = s_chip.ticks;
}
void dsp_reset() { static bool begun; if (!begun) { begun = true; ax_begin(); s_spu = begin(); } if (s_spu) { through(); s_answered = s_chip.head; } s_out.clear(); s_loading = true; s_program = false; s_expect = 0; s_raise = false; say(ROM, false); }
bool dsp_answer(uint32_t* mail, bool take) { hear(); if (s_out.empty()) return false; *mail = s_out.front(); if (take) s_out.pop_front(); return true; }
bool dsp_frame() { hear(); const bool r = s_raise; s_raise = false; return r; }
uint64_t dsp_frames() { return s_frames; }
static uint64_t s_took;
uint64_t dsp_ticks() { return s_took; }
void dsp_mail(uint32_t m) {
    if (s_loading) {  // pairs: what, then the value
        if (s_expect) { if (s_expect == 0x80F3D001u) { s_loading = false; s_program = true; ps3_log("[sound] the chip's program starts\n"); say(INIT, true); } s_expect = 0; return; }
        s_expect = m; return;
    }
    if (s_expect) { const uint32_t n = s_expect; s_expect = 0; s_frames++; const uint64_t t = ticks(); const uint32_t list = cached(m); if (s_test) { test(list, n); s_answered = s_chip.head; say(YIELD, true); } else if (s_spu) send(list, n); else { ax_run(list, n); say(YIELD, true); } s_took += ticks() - t; return; }
    switch (m >> 16) {
        case 0xBABE: s_expect = m & 0xFFFF; return;
        case 0xCDD1:
            if (m == 0xCDD10000u) say(RESUME, true);
            else if (m == 0xCDD10001u) { s_loading = true; s_expect = 0; }
            else if (m == 0xCDD10002u) dsp_reset();
            return;
    }
    ps3_log("[sound] a mail nobody knows: %08x\n", unsigned(m));
}
