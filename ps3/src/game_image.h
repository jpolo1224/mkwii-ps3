// Mario Kart Wii's code files as the Wii has them in memory: main.dol and the one module, StaticR.rel, from the player's
// disc (US version). The game loads that module once, always to the same place. From brawl-ps3.
// The same code runs on the PS3 and in the tools on a computer.
//
// A Wii loads most modules into the same few places in turn: every fighter, every stage. Code converted ahead of time
// needs one address for each instruction, so here every module has a home of its own, behind the game's memory. When the
// game links one (OSLink), it is put together in its home instead of where the file was read to. The seven that the game
// loads once at its start, and never lets go, stay where it puts them.
#pragma once
#include <cstdint>
#include <cstddef>

namespace game {
constexpr uint32_t WHERE = 0x02000000u, WHERE_SIZE = 9u << 20;  // so far behind an instruction of the game's code lies where it went in ours; that much memory
constexpr uint32_t MEM1 = 0x80000000u, HOMES = 0x81800000u, IMAGE_END = 0x81800000u;  // everything the files fill lies in this range

struct Range { uint32_t from, to; };
struct Module {
    char name[28]; uint32_t id, image, bss, bss_size, fixed, sum;  // fixed: what is left of the file once it is linked; sum: of the file before that
    uint32_t sections, at[24];  // where each lies; the lowest bit: code
    bool stays;                 // one of the seven
};
constexpr int MODULES = 8;
struct Stays { const char* name; uint32_t image, bss; };
constexpr Stays STAYS[] = {{"StaticR", 0x8050BF60u, 0x809B8F20u}};  // WiiCompiled: projects/mkwii-ntsc-u
// Where a branch leads. The image is larger than the 32 MB one reaches, but smaller than the 64 MB its 26 bits can tell
// apart: one that seems to leave the image has gone round.
constexpr uint32_t branch(uint32_t from, uint32_t w) {
    uint32_t t = (w & 2 ? 0 : from) + (uint32_t(int32_t(w << 6) >> 6) & ~3u);
    if (!(w & 2)) { if (t < MEM1) t += 0x04000000u; else if (t >= IMAGE_END) t -= 0x04000000u; }
    return t;
}
constexpr uint32_t ENTRY = 0x800060A4u, SDA = 0x80388880u, SDA2 = 0x8038AC20u;
// What r13 holds on the PS3. The game's own value leaves no free place in its reach for what our code and the game's share
// (tools/lift/lift.h), so ours is this much further down, and every use of r13 is moved up by as much.
constexpr uint32_t R13 = 0x80388880u;  // here the game's own value reaches the bottom of its main stack as well
// what the start code copies and clears: a table that lies among the code, and has to stay as it is
constexpr Range START_TABLE = {0x800063A0u, 0x80006460u};
// The Wii's processor can turn part of its cache into 16 KB of memory at 0xE0000000. Here that memory lies elsewhere for the
// functions that use it: archives and models, and films.
constexpr uint32_t LOCKED_CACHE = 0x93700000u, WII_LOCKED_CACHE = 0xE0000000u;
constexpr Range LOCKED_CACHE_USERS[] = {{0, 0}};  // TODO: not looked for yet
// The game wipes the unused part of its main stack when it sets up threads. The shared block lies at the bottom of that
// stack, so the stack ends above it: the place that makes the address, and the new end.
constexpr uint32_t STACK_END_AT = 0x801A9608u, STACK_END = 0x80385B00u, WII_STACK_END = 0x80384DFCu;
// Runs a function with the processor's address translation off, only to set that translation up: it returns at once.
constexpr uint32_t REAL_MODE = 0x801A7BF4u;

// Functions of the game's that run as they are unless something waits for the game (the shared block's PEND): then ours is
// called instead (kernel.cpp).
// Places in the middle of a function where ours (ps3_hooks, fast.cpp) is asked first. It gets the game's r25 to r31 and its
// stack, and says where the game's code goes on: 0 where it was, as nothing has been done, 1 to 5 at that place of HOOK_TO.
// HOOK_BACK: what the game still wants in r3 to r7 where nothing was done: the register that has it too, 0 for a zero.
constexpr uint32_t HOOKS[] = {0x80064AC4u};
constexpr uint8_t HOOK_BACK[][5] = {{28, 29, 30, 31, 0}};
constexpr uint32_t HOOK_TO[][5] = {{0x80064CA8u, 0x80064E68u, 0x80064F04u, 0x80064F04u, 0x80064D58u}};
// nw4r::math::SinFIdx and CosFIdx, their table, and where 65536 lies from r2
constexpr uint32_t SINE_COSINE[] = {0x80085070u, 0x800850E0u}, SINE_TABLE = 0x80247CF8u; constexpr int SINE_LIMIT = -28960;
// Whole functions that ours (ps3_big, fast_big.cpp) stand in for, unless they say that this time the game's is needed
constexpr uint32_t BIG[] = {0x800619E0u, 0x80066D30u, 0x8005D090u, 0x8005C0E0u, 0x8006B080u, 0x80063620u, 0x800637D0u, 0x80066A00u,
    0x801A86B8u, 0x801A84CCu, 0x801ADEC0u,   // these leave the game: to the Wii's menu, the Wii off, another title
    0x8023AB28u};   // the game begins to draw a picture (its own code does it): chains_begin
// The heads of loops where ours (ps3_loops, fast_big.cpp) does as many turns as it can: it may change the game's r14 to r31
// functions (from, to) that count with so many pairs at once that the PS3's floats do not reach: they put away some more of
// their caller's, and give them back at the end. Only for the game's main thread, and functions that do not call themselves.
struct Lends { uint32_t from, to; int n; };
constexpr Lends LENDS[] = {{0x807B1E24u, 0x807B24A0u, 6}, {0x807B24A0u, 0x807B2AB4u, 6}};
constexpr uint32_t LOOPS[] = {0x80067DFCu, 0x80068B80u};
constexpr uint32_t LOOP_TO[][2] = {{0x800679CCu, 0x80067E08u}, {0x80068A6Cu, 0x80068B8Cu}};
constexpr uint32_t SOFT[] = {0x801A6520u, 0x801A6534u};
// Small functions that ours in fast.cpp stand in for, in their order: a copy, a fill, lines of zeros, and the four that write
// lines of the cache back; the product of two matrices, the matrix that turns back, a turn as a matrix, a product with four
// rows, one matrix times many, the matrix for directions. 0: this game has none.
constexpr uint32_t FAST[] = {0x80005F34u, 0x80005F84u, 0x801A1644u, 0x801A158Cu, 0x801A15BCu, 0x801A15ECu, 0x801A1618u, 0x80199CC4u, 0x80199F28u, 0x8019A440u, 0, 0x80199D90u, 0x8019A020u, 0x8012B790u, 0x80067ED0u, 0x800858A0u, 0x800541D0u, 0x80054050u};  // the last seven: looked for, not found for sure
// Where the blended bones are made, and the sines and cosines of 256 parts of a turn with how much they rise
constexpr uint32_t BLEND_WORK = 0x802B9280u, SINES = 0x80247CF8u;
// What the library for models (nw4r::g3d) keeps where, for fast_big.cpp and fast_draw.cpp: the cameras of the scene, the state of
// the graphics library, where a model's own numbers begin in its file, what tells an animation from a mix of some; its constants
// 1, 0, -1e18 and 256 / 360
constexpr uint32_t CAMERAS = 0x802B7734u, GX_STATE = SDA2 - 26840u, MODEL = 76, OF_ONE = 0x8005D090u, OF_MIX = 0x8005C0E0u;
constexpr uint32_t ONE = SDA2 - 29448u, NONE = SDA2 - 29456u, FAR = SDA2 - 26736u, DEGREES = SDA2 - 29776u;
// What throws lines of the cache away: the PS3's caches agree with memory by themselves
constexpr uint32_t CACHE[] = {0x801A1560u, 0x801BB040u};
constexpr uint32_t ROOT = 0x80018960u;
// Places that our code enters: the idle loop, and the handlers for interrupts and the clock
constexpr uint32_t IDLE = 0x801A9CB4u, IDLE_DONE = 0x801A9CC0u, DISPATCH = 0x801A699Cu, DECREMENTER = 0x801A09DCu, RESCHEDULE = 0x801A9D90u;
constexpr uint32_t INSIDE[] = {IDLE, IDLE_DONE, DISPATCH, DECREMENTER, RESCHEDULE, 0x8020FDA8u, 0x8020FDB0u /* pace.cpp */};

// Loops that wait for an interrupt to change something, without a call to the system: each turn passes through our code
// first (kernel.cpp: Waiting), where interrupts are taken. Found by tools-local/scan.py: they load, compare and go back
constexpr uint32_t WAITS[] = {0x801A32D0u, 0x801A3324u, 0x801A3378u, 0x801A34B4u, 0x801A34FCu, 0x801A3708u, 0x801A379Cu, 0x801A3E6Cu, 0x801631B0u, 0x8016327Cu, 0x801634CCu, 0x801643E8u, 0x80164424u, 0x80164490u, 0x801644CCu, 0x80124300u, 0x80124344u, 0x801269E4u, 0x800BBCE4u, 0x800BBE80u, 0x800BBF28u, 0x800BC0B0u, 0x800BC154u, 0x800BC4ACu, 0x802135BCu};  // the library's; the game's own are still to be looked for
constexpr uint32_t STOPS[] = {0}, NEXT_PICTURE = 0;
constexpr uint32_t WAIT_SKIP = 16;  // bytes of ours in front of the loop's own first instruction

struct Part { uint32_t from, to; };
constexpr Part UNSURE[] = {{0, 0}};
inline bool nowhere(uint32_t a) {  // no memory of a Wii is there, nor its hardware
    const uint32_t m = a >= 0xC0000000u ? a - 0x40000000u : a;
    return m - 0x80000000u >= 0x01800000u && m - 0x90000000u >= 0x04000000u && a >> 25 != 0xCC000000u >> 25 && a < 0xE0000000u;
}
constexpr uint32_t CALLERS[] = {0}, CALLED[] = {0}, STAGE_CODE = 0;
inline bool wants_caller(uint32_t pc) { for (uint32_t a : CALLERS) if (a == pc) return true; return false; }
inline bool unsure(uint32_t pc) { for (const Part& p : UNSURE) if (pc >= p.from && pc < p.to) return true; return false; }

// Where the game walks along a list, the next things in it are asked for ahead of time: a PS3 waits some 450 steps for a line
// of 128 bytes that is in none of its caches (tools/cache.cpp says where it waits). Before the instruction at `at`: the word
// at reg + index + offset is an address (when `follow`), and the lines at that + near and that + far are asked for (far 0:
// only the one). It may be any number: asking for a line that does not exist does nothing. The word itself has to lie in memory.
struct Ahead { uint32_t at; uint8_t reg, index; int16_t offset; bool follow; int16_t near, far; };
constexpr Ahead AHEAD[] = {   // the scene's groups go through an array of their things: the one three places on
    {0x8006E7BCu, 3, 27, 12, true, 0, 204}, {0x8006E890u, 3, 27, 12, true, 0, 204}, {0x8006E9B8u, 3, 27, 12, true, 0, 204}, {0x8006EA74u, 3, 28, 12, true, 0, 204},
};

struct Image {
    uint8_t* mem;          // stands for MEM1
#ifdef __PPU__
    Range code[512]; int codes = 0;
#else
    Range code[8192]; int codes = 0;   // a mod's hooks are a piece each (tools/lift/codes.cpp)
#endif
    Range bss[MODULES + 1]; int bsses = 0;
    // called for every word a module's relocations fill with an address
    void (*pointer)(void* user, uint32_t at, uint32_t value) = nullptr; void* user = nullptr;
    const char* error = nullptr;
};
inline uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
inline uint32_t be16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
inline void put32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
inline void put16(uint8_t* p, uint32_t v) { p[0] = v >> 8; p[1] = v; }

bool load_dol(Image& im, const uint8_t* dol, size_t n);
bool describe(Module& m, const char* name, const uint8_t* file, size_t n);  // what the file says of itself
bool give_homes(Module* m, int count);                                     // sorts them by number and settles where each goes
const Module* find(const Module* all, int count, uint32_t id, uint32_t sum = 0);  // sum 0: the first of that number
uint32_t file_sum(const uint8_t* file, uint32_t fixed);
// Puts a module together in its home.
struct File { const uint8_t* at; size_t size; };  // size 0: in the game's memory, where its tables may lie elsewhere
bool link(Image& im, const Module* all, int count, const Module& m, File file);
}
