// Puts the game in memory the way a Wii does, then enters it.
#include "game_image.h"
#include "gx_front.h"
#include "import.h"
#include "online.h"
#include "ios.h"
#include "menu.h"
#include "miis.h"
#include "ps3_runtime.h"
#include <string>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <memory>
#include <pthread.h>
#include <ppu-lv2.h>
#include <sys/process.h>
#include <sys/stat.h>
#include <unistd.h>

SYS_PROCESS_PARAM(1001, 0x100000)
extern "C" { extern FILE *ps3_log_err, *ps3_log_out; void ps3_call_game(uint32_t address, CpuContext*); }  // ps3/compat/ps3compat.c, glue.S
void kernel_start();
void ps3_free_memory(unsigned* system, unsigned* own);
// For ARMSX3, which shows on Discord what is being played: the version's title (the fifth thing in its line of versions.txt; none, no
// title), which picture, and whether a match over the network runs. The whole file each time: a line that is not there is not shown
void ps3_presence(const char* text, int players, int most) {
    std::string title; if (FILE* f = fopen(PS3_USRDIR "/versions.txt", "r")) { char l[256]; for (int i = 0; i <= (pack_start ? 1 : 0); i++) title = fgets(l, sizeof l, f) ? l : ""; fclose(f); }
    for (int i = 0; i < 4; i++) { const size_t q = title.find('|'); title = q == std::string::npos ? "" : title.substr(q + 1); }
    title = title.substr(0, title.find_first_of("|\r\n"));
    FILE* f = fopen(PS3_USRDIR "/presence.txt", "w"); if (!f) return;
    if (!title.empty()) fprintf(f, "title=%s\n", title.c_str());
    if (pack_start) fputs("pack=1\n", f);
    if (text) { fprintf(f, "text=%s\n", text); if (players > 0 && players <= most) fprintf(f, "players=%d\nmax=%d\n", players, most); }
    fclose(f);
}
namespace {
size_t readTo(const char* name, uint8_t* to, size_t room) {
    char path[256]; snprintf(path, sizeof path, PS3_USRDIR "/disc/%s", name);
    FILE* in = fopen(path, "rb"); if (!in) ps3_fatal("cannot open %s", path);
    fseek(in, 0, SEEK_END); const size_t n = size_t(ftell(in)); fseek(in, 0, SEEK_SET);
    if (n > room || fread(to, 1, n, in) != n) ps3_fatal("cannot read %s", path);
    fclose(in); return n;
}
// Files are read here on their way: this part of the game's memory is empty until it starts, and room of our own for it would
// lie between what the drawing takes meanwhile and be lost for good
constexpr uint32_t SPARE = 0x91000000u;
void loadGame() {
    constexpr size_t MOST = 9 << 20; uint8_t* const file = ram(SPARE);
    game::Image im{}; im.mem = ram(game::MEM1);
    const size_t n = readTo("sys/main.dol", file, MOST);
    if (!game::load_dol(im, file, n)) ps3_fatal("%s", im.error);
    std::memset(file, 0, n);
    ps3_fill_places(game::MEM1, 0x80384DC0u);  // each module's when the game links it (modules.cpp)
}
// What a Wii leaves at the bottom of its memory for the game
void lowMemory() {
    readTo("sys/boot.bin", ram(0x90000000u), 0x1000); std::memcpy(ram(0x80000000u), ram(0x90000000u), 32); std::memset(ram(0x90000000u), 0, 0x1000);
    const uint32_t revision = at(0x80000004u) & 0xFFFFu;
    if (std::memcmp(ram(0x80000000u), "RMCE01", 6) || revision != 0) ps3_fatal("this is not the disc this program is made for (USA)");
    uint8_t* const fst = ram(SPARE); uint32_t n = uint32_t(readTo("sys/fst.bin", fst, 2 << 20)); if (pack_files) n = pack_files(fst, n, 2 << 20); const uint32_t at_ = (0x81800000u - n) & ~31u, info = at_ - 0x2000;
    std::memcpy(ram(at_), fst, n); std::memset(fst, 0, n); readTo("sys/bi2.bin", ram(info), 0x2000);
    // The game measures time with the processor's clock, which on a PS3 runs at 79.8 MHz: four times that is the bus it is told of
    const uint32_t bus = uint32_t(TICKS) * 4;
    const uint32_t list[][2] = {
        {0x80000020u, 0x0D15EA5Eu}, {0x80000024u, 1}, {0x80000028u, 0x01800000u}, {0x8000002Cu, 0x23}, {0x80000030u, 0}, {0x80000034u, info}, {0x80000038u, at_}, {0x8000003Cu, n},
        {0x800000CCu, 0}, {0x800000ECu, 0x81800000u}, {0x800000F0u, 0x01800000u}, {0x800000F4u, info}, {0x800000F8u, bus}, {0x800000FCu, bus * 3},
        {0x80003100u, 0x01800000u}, {0x80003104u, 0x01800000u}, {0x80003108u, 0x81800000u}, {0x8000310Cu, 0}, {0x80003110u, 0}, {0x80003118u, 0x04000000u}, {0x8000311Cu, 0x04000000u},
        {0x80003120u, 0x93600000u}, {0x80003124u, 0x90000800u}, {0x80003128u, 0x935E0000u}, {0x80003130u, 0x935E0000u}, {0x80003134u, 0x93600000u}, {0x80003138u, 0x11},
        {0x80003140u, 0x00240412u}, {0x80003144u, 0x00062507u}, {0x80003148u, 0x93600000u}, {0x8000314Cu, 0x93620000u}, {0x80003180u, at(0x80000000u)}, {0x80003184u, 0x80000000u}, {0x80003158u, 0x0000FF16u}, {0x8000315Cu, 0x80000000u}, {0x80003188u, 0x00240412u}, {0x80003194u, 0}};
    for (auto& e : list) at(e[0]) = e[1];
    // Before a game begins, a Wii's menu sets the processor's clock to the time since 2000. Here the game's code adds this to the
    // upper half it reads (tools/lift): differences and the lower half stay as they are, and the date is right to half a minute.
    int zone = 0, summer = 0; lv2syscall2(144, uint32_t(uintptr_t(&zone)), uint32_t(uintptr_t(&summer)));  // sys_time_get_timezone, in minutes
    const int64_t since = int64_t(time(nullptr)) - 946684800 + 60 * (zone + summer), behind = since > 0 ? since * int64_t(TICKS) - int64_t(ticks()) : 0;
    at(DATE) = behind > 0 ? uint32_t((behind + 0x80000000ll) >> 32) : 0;
    ps3_log("[ps3] %lld seconds since 2000 (zone %d + %d minutes), clock %u ahead\n", (long long)since, zone, summer, unsigned(at(DATE)));
}
void* watch(void*) {
    for (unsigned s = 1;; s++) { sleep(1); if (s == 3 || s == 8 || s == 20 || s == 40 || s % 60 == 0) kernel_status(); }
}
void say_free(const char* when) { unsigned system, own; ps3_free_memory(&system, &own); ps3_log("[ps3] %s: %u KB of memory not taken, %u KB free in what was\n", when, system, own); }
void* run(void*) {
    ps3_presence(nullptr, 0, 0);
    ps3_start_runtime(); say_free("at the start");
    if (!ps3_map_memory()) return nullptr;
    say_free("with the game's memory");
    if (!import_files()) ps3_quit("no game to play");
    std::vector<Version> versions; if (!pack_start) versions = import_versions();  // its windows need the screen to themselves
    if (pack_start && !import_fetch()) { ps3_program[0] = 0; ps3_again(); }
    if (pack_start && online_account) { const char* const asked = PS3_USRDIR "/data/account.txt"; const bool open = !access(asked, F_OK); if (open) unlink(asked); online_account(PS3_USRDIR "/net", open); }
    settings_load(); gx::start(); say_free("with the drawing"); menu_choose(versions);
    loadGame(); ps3_start_shared_block(); lowMemory();
    ps3_log("[ps3] the game is in memory\n");
    if (pack_start) pack_start();
    say_free("with the pack");
    kernel_start(); hw_start(); ios_start(); miis_start();
    pthread_t w; pthread_create(&w, nullptr, watch, nullptr);
    static CpuContext cpu; cpu.gpr[1] = 0x817C0000u;
    if (pack_net_start) pack_net_start();
    ps3_log("[ps3] entering the game\n");
    ps3_call_game(game::ENTRY, &cpu);
    ps3_log("[ps3] the game returned\n");
    return nullptr;
}
}
void ps3_free_memory(unsigned* system, unsigned* own) {
    uint32_t info[2] = {}; lv2syscall1(352, uint64_t(uintptr_t(info))); *system = info[1] >> 10; *own = unsigned(mallinfo().fordblks) >> 10;
}
// The game's messages, in the log
GAME_FUNCTION(0x801A2530, OSReport) {
    static char line[1024]; size_t n = 0; unsigned g = 4, f = 1; uint32_t more = c.gpr[1] + 8;
    auto whole = [&]() -> uint32_t { if (g <= 10) return c.gpr[g++]; const uint32_t v = at(more); more += 4; return v; };
    for (const char* p = reinterpret_cast<const char*>(ram(c.gpr[3])); *p && n < sizeof line - 80; p++) {
        if (*p != '%') { line[n++] = *p; continue; }
        char form[24]; size_t k = 0; form[k++] = '%'; p++;
        while (*p && !strchr("diouxXcspfeEgG%", *p) && k < 16) { if (*p != 'l' && *p != 'h') form[k++] = *p; p++; }
        if (!*p) break;
        form[k++] = *p; form[k] = 0;
        if (*p == '%') line[n++] = '%';
        else if (*p == 's') { const uint32_t s = whole(); n += size_t(snprintf(line + n, 60, "%.55s", inRam(s, 1) ? reinterpret_cast<const char*>(ram(s)) : "?")); }
        else if (strchr("feEgG", *p)) n += size_t(snprintf(line + n, 40, form, f <= 8 ? c.fpr[f++] : 0.0));
        else if (*p == 'p') n += size_t(snprintf(line + n, 40, "%08x", unsigned(whole())));
        else n += size_t(snprintf(line + n, 40, form, whole()));
        if (n > sizeof line - 80) break;
    }
    line[n] = 0; ps3_log("[game] %s%s", line, n && line[n - 1] == '\n' ? "" : "\n");
    return false;
}
// Sets up the Wii's address translation, which is not needed here
GAME_FUNCTION(0x801A7BF4, RealMode) { (void)c; return false; }

// The logs stop growing at 16 MB each: a loop that complains must not fill the player's disk
static _READ_WRITE_RETURN_TYPE (*s_write[2])(struct _reent*, void*, const char*, int);
static size_t s_written[2];
template <int I> static _READ_WRITE_RETURN_TYPE capped(struct _reent* r, void* c, const char* b, int n) {
    if (s_written[I] > (16u << 20)) return n;
    s_written[I] += size_t(n); return s_write[I](r, c, b, n);
}
template <int I> static void cap(FILE* f) { s_write[I] = f->_write; f->_write = capped<I>; }
char ps3_program[256];  // where this program lies
int main(int argc, char** argv) {
    if (argc > 0 && argv && argv[0]) snprintf(ps3_program, sizeof ps3_program, "%s", argv[0]);
    freopen(PS3_USRDIR "/log.txt", "w", stderr); setvbuf(stderr, nullptr, _IOLBF, 1024);
    freopen(PS3_USRDIR "/out.txt", "w", stdout); setvbuf(stdout, nullptr, _IOLBF, 1024);
    cap<0>(stderr); cap<1>(stdout); ps3_log_err = stderr; ps3_log_out = stdout;
    mkdir(PS3_USRDIR "/data", 0777);
    ps3_log("[ps3] " PS3_ID "\n");
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 1 << 20);
    pthread_t t; if (pthread_create(&t, &a, run, nullptr)) ps3_fatal("cannot start the game's thread");
    pthread_join(t, nullptr);
    return 0;
}
