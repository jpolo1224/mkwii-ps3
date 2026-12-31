// The player's own files, found on a USB drive and copied to the console: the folder Dolphin makes when it extracts the
// disc (sys and files; a whole disc image does not fit on a FAT32 drive).
#include "import.h"
#include "online.h"
#include "ps3_runtime.h"
#include "unzip.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <malloc.h>
#include <map>
#include <pthread.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <ppu-lv2.h>
#include <sys/memory.h>
#include <sysutil/msg.h>
#include <sysutil/osk.h>
#include <sysutil/sysutil.h>
#include <unistd.h>
#include <vector>

extern "C" { int rsx_video_init(void); void rsx_frame_begin(void); void rsx_clear(uint32_t); void rsx_efb_to_display(void); void rsx_frame_end(void); }

namespace {
struct File { std::string path; uint64_t size; };
enum Kind { NONE, GOOD, OTHER };  // OTHER: the game, from another region or revision

bool ends(const std::string& s, const char* with) { const size_t n = strlen(with); return s.size() > n && !strcasecmp(s.c_str() + s.size() - n, with); }
bool isFolder(const std::string& p) { struct stat st; return !stat(p.c_str(), &st) && S_ISDIR(st.st_mode); }
int64_t sizeOf(const std::string& p) { struct stat st; return stat(p.c_str(), &st) || S_ISDIR(st.st_mode) ? -1 : int64_t(st.st_size); }
std::vector<std::string> names(const std::string& dir) {
    std::vector<std::string> out;
    if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') out.push_back(e->d_name); closedir(d); }
    std::sort(out.begin(), out.end());
    return out;
}
void alive();  // below: the picture goes on while files are looked for
uint32_t sum(const void* p, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const unsigned char*>(p)[i]) * 16777619u; return h; }
Kind kind(const std::string& dir) {
    unsigned char b[8];
    FILE* f = fopen((dir + "/sys/boot.bin").c_str(), "rb");
    if (!f) return NONE;
    const bool ok = fread(b, sizeof b, 1, f) == 1; fclose(f);
    if (!ok || sum(b, 3) != 0xB2E269B1u) return NONE;
    if (sum(b, 8) != 0xF0F1A347u) return OTHER;  // the disc's name and revision
    const int64_t size = sizeOf(dir + "/sys/main.dol");
    return size < 0 || !isFolder(dir + "/files") ? NONE : size == 2749248 ? GOOD : OTHER;
}
// ---- the system's own windows, over a black picture
volatile int s_keyboard;  // 1: on its way or up, 2: typed or left, 3: gone
void event(u64 status, u64, void*) {
    if (status == SYSUTIL_EXIT_GAME) ps3_quit("while there is no game yet");
    if (status == SYSUTIL_OSK_INPUT_CANCELED) oskAbort();
    else if (status == SYSUTIL_OSK_DONE) s_keyboard = 2;
    else if (status == SYSUTIL_OSK_UNLOADED) s_keyboard = 3;
}
bool screen() {
    static int up = -1;
    if (up < 0) { up = rsx_video_init() == 0; if (up) sysUtilRegisterCallback(SYSUTIL_EVENT_SLOT0, event, nullptr); }
    return up == 1;
}
void show() { rsx_frame_begin(); rsx_clear(0xFF000000u); rsx_efb_to_display(); rsx_frame_end(); sysUtilCheckCallback(); }
void settle() { for (int i = 0; i < 20; i++) show(); }  // a window fades
// The system refuses a window while the one before it is still closing: tried for two seconds
bool window(msgType type, const char* text, msgDialogCallback answer) {
    s32 e = 0;
    for (int i = 0; i < 120; i++) { if (!(e = msgDialogOpen2(type, text, answer, nullptr, nullptr))) return true; show(); }
    ps3_log("[import] no window: %x\n", unsigned(e)); return false;
}
volatile int s_answer;
void answered(msgButton b, void*) { s_answer = b == MSG_DIALOG_BTN_YES ? 1 : 2; }
bool ask(const char* text, bool question) {
    if (!screen()) return false;
    s_answer = 0;
    show();
    if (!window(msgType(MSG_DIALOG_NORMAL | (question ? MSG_DIALOG_BTN_TYPE_YESNO : MSG_DIALOG_BTN_TYPE_OK)), text, answered)) return false;
    static const bool test = !access(PS3_USRDIR "/debug/yes.txt", F_OK); if (test) { for (int i = 0; i < 90 && !s_answer; i++) show(); if (!s_answer) { msgDialogAbort(); s_answer = 1; } ps3_log("[import] yes to: %.60s\n", text); }  // for tests nobody watches
    while (!s_answer) show();
    settle();
    return s_answer == 1;
}

uint64_t s_shown;
void alive() { if (ticks() - s_shown > TICKS / 20 && screen()) { show(); s_shown = ticks(); } }  // a picture waits for the screen: not one for each file
// Up before the first slow thing: on a console, thousands of files on a USB drive take long, and a black screen looks like a hang
struct Wait {
    bool open;
    explicit Wait(const char* text) { open = false; if (!screen()) return; show(); open = window(msgType(MSG_DIALOG_NORMAL | MSG_DIALOG_MUTE_ON | MSG_DIALOG_DISABLE_CANCEL_ON), text, nullptr); settle(); }
    ~Wait() { if (open) msgDialogAbort(); if (screen()) settle(); }
};
struct Bar {
    bool open; int at = 0; uint64_t all, done = 0;
    Bar(const char* text, uint64_t bytes) : all(bytes ? bytes : 1) {
        open = false; if (!screen()) return;  // the first thing the player sees may be this
        show(); open = window(msgType(MSG_DIALOG_MUTE_ON | MSG_DIALOG_SINGLE_PROGRESSBAR | MSG_DIALOG_DISABLE_CANCEL_ON), text, nullptr);
    }
    void add(uint64_t n) {
        done += n; const int percent = int(std::min<uint64_t>(done * 100 / all, 100));
        if (open && percent > at) { msgDialogProgressBarInc(MSG_PROGRESSBAR_INDEX0, percent - at); at = percent; }
        alive();
    }
    ~Bar() { if (open) msgDialogAbort(); if (screen()) settle(); }
};
#include "disc_sums.inc"
// A file's check number, a piece at a time; a piece has a multiple of 8 bytes, but for the last one (tools/disc_sums.py has the same)
struct Sum {
    uint64_t h = 0xCBF29CE484222325ull;
    void add(char* p, size_t n) { while (n & 7) p[n++] = 0; const uint64_t* w = reinterpret_cast<const uint64_t*>(p); for (size_t i = 0; i < n / 8; i++) h = (h ^ w[i]) * 0x100000001B3ull; }
    uint32_t value() const { return uint32_t(h >> 32) ^ uint32_t(h); }
};
typedef std::map<std::string, uint32_t> Wanted;  // a file of the game and its check number
struct Content { std::vector<std::string> folders; std::vector<File> files; uint64_t bytes = 0; };
// Is every file there that the disc's own list has, at its size? A folder can be extracted or copied in part.
bool whole(const std::string& dir, Wanted* wanted = nullptr, Content* content = nullptr) {
    std::vector<unsigned char> l(size_t(std::max<int64_t>(sizeOf(dir + "/sys/fst.bin"), 0)));
    FILE* f = l.size() < 12 ? nullptr : fopen((dir + "/sys/fst.bin").c_str(), "rb"); if (!f) return false;
    const bool ok = fread(l.data(), 1, l.size(), f) == l.size(); fclose(f);
    auto w = [&](size_t at) { return uint32_t(l[at]) << 24 | l[at + 1] << 16 | l[at + 2] << 8 | l[at + 3]; };
    const size_t n = w(8), names = 12 * n; if (!ok || !n || n > l.size() / 12 || names >= l.size() || l.back()) return false;
    const bool known = wanted && n == sizeof SUMS / sizeof *SUMS; if (known) (*wanted)["/sys/main.dol"] = SUMS[0];
    std::vector<std::pair<size_t, std::string>> in{{n, dir + "/files"}};
    if (content) content->folders.push_back("/files");
    Bar bar("Looking at the game's files.", n);
    // debug/part.txt: for tests with only some of the disc's files
    FILE* t = fopen(PS3_USRDIR "/debug/part.txt", "r"); const bool part = t != nullptr; if (t) fclose(t); unsigned lacking = 0;
    for (size_t i = 1; i < n; i++) {
        bar.add(1);
        while (in.size() > 1 && i >= in.back().first) in.pop_back();
        const size_t name = names + (w(12 * i) & 0xFFFFFF); if (name >= l.size()) return false;
        const std::string p = in.back().second + "/" + reinterpret_cast<const char*>(&l[name]);
        if (l[12 * i]) { in.push_back({w(12 * i + 8), p}); if (content) content->folders.push_back(p.substr(dir.size())); continue; }
        if (in.size() == 1 && !strncmp(reinterpret_cast<const char*>(&l[name]), "dummy", 5)) continue;  // 400 MB that only fill the disc
        if (sizeOf(p) != int64_t(w(12 * i + 8))) { if (part) { lacking++; continue; } ps3_log("[import] missing or not whole: %s\n", p.c_str()); return false; }
        if (known) (*wanted)[p.substr(dir.size())] = SUMS[i];
        if (content) { content->files.push_back({p.substr(dir.size()), w(12 * i + 8)}); content->bytes += w(12 * i + 8); }
    }
    if (lacking) ps3_log("[import] %u files are not there, as asked\n", lacking);
    return true;
}
// Down to a few folders deep, as Dolphin puts the game into one named DATA and players have their own order
Kind search(const std::string& dir, int depth, int& left, std::string* found, bool* image) {
    Kind best = kind(dir);
    if (best == GOOD) { *found = dir; return GOOD; }
    if (left-- <= 0) return best;
    for (const std::string& n : names(dir)) {
        alive();
        const std::string p = dir + "/" + n;
        if (ends(n, ".rvz") || ends(n, ".wbfs") || ends(n, ".iso") || ends(n, ".wia") || ends(n, ".ciso")) { *image = true; continue; }
        if (depth <= 0 || left <= 0 || !isFolder(p)) continue;
        const Kind k = search(p, depth - 1, left, found, image);
        if (k == GOOD) return k;
        if (k != NONE) best = k;
    }
    return best;
}
std::vector<std::string> drives() {
    std::vector<std::string> out;
    for (int i = 0; i < 8; i++) { char d[32]; snprintf(d, sizeof d, "/dev_usb%03d", i); if (isFolder(d)) out.push_back(d); }
    return out;
}

uint64_t room() {  // at once on a console; ARMSX3 and RPCS3 count every file of every game for it, minutes on a memory card: not on a black screen
    struct Asked { uint64_t free = 0; std::atomic<bool> over{false}; } asked;
    const auto look = [](void* p) -> void* {
        u64 all = 0, ours = 0; lv2syscall3(840, (u64)(uintptr_t)"/dev_hdd0", (u64)(uintptr_t)&all, (u64)(uintptr_t)&ours);
        Asked& a = *static_cast<Asked*>(p); a.free = p1 ? 0 : ours; a.over = true; return nullptr;
    };
    pthread_t t; if (!screen() || pthread_create(&t, nullptr, look, &asked)) { look(&asked); return asked.free; }
    const uint64_t began = ticks(); while (!asked.over && ticks() - began < TICKS / 2) usleep(2000);
    if (!asked.over) { Wait w("Checking the free space. With many games installed this can take a few minutes."); while (!asked.over) show(); }
    pthread_join(t, nullptr); return asked.free;
}
constexpr uint64_t SPARE = 64ull << 20;
bool enough(uint64_t bytes) {
    if (room() >= bytes + SPARE) return true;
    char say[160]; snprintf(say, sizeof say, "There is not enough free space on the console. This needs %u MB.", unsigned((bytes >> 20) + 64));
    ask(say, false);
    return false;
}
constexpr size_t PIECE = 1 << 20;
bool copy(const File& from, const std::string& to, char* piece, Bar& bar, Sum& sum) {
    FILE *in = fopen(from.path.c_str(), "rb"), *out = fopen(to.c_str(), "wb");
    if (in) setvbuf(in, nullptr, _IONBF, 0);
    if (out) setvbuf(out, nullptr, _IONBF, 0);
    bool ok = in && out;
    for (uint64_t left = from.size; ok && left;) {
        const size_t n = size_t(std::min<uint64_t>(PIECE, left));
        ok = fread(piece, 1, n, in) == n && fwrite(piece, 1, n, out) == n;
        if (ok) sum.add(piece, n);
        left -= n; bar.add(n);
    }
    if (in) fclose(in);
    if (out && fclose(out)) ok = false;
    return ok && sizeOf(to) == int64_t(from.size);
}
const char* const FAILED = "The files could not be copied. Check the USB drive and try again.";

// ---- the game
#define DISC PS3_USRDIR "/disc"
const char* const CHECKED = "/checked.txt";  // in the game's folder: all of it was looked at once
void mark(const std::string& dir) { if (FILE* f = fopen((dir + CHECKED).c_str(), "w")) fclose(f); }
// Files that are not what the disc has. A level that needs a damaged one would load forever, so it is said now.
bool playAnyway(const std::vector<std::string>& bad) {
    std::string say = bad.size() == 1 ? "This file is not the same as on the original disc:\n" : std::to_string(unsigned(bad.size())) + " files are not the same as on the original disc:\n";
    for (size_t i = 0; i < bad.size() && i < 4; i++) say += "\n" + bad[i].substr(0, 60);
    if (bad.size() > 4) say += "\n...";
    say += "\n\nA damaged file can stop the game. Extract the disc again with Dolphin and copy the whole folder. If you changed the game's files yourself, you can go on.\n\nPlay anyway?";
    return ask(say.c_str(), true);
}
void list(const std::string& root, const std::string& at, std::vector<std::string>& folders, std::vector<File>& files, uint64_t& bytes) {
    folders.push_back(at);
    for (const std::string& n : names(root + at)) {
        const std::string p = at + "/" + n;
        if (isFolder(root + p)) { list(root, p, folders, files, bytes); continue; }
        const int64_t size = sizeOf(root + p);
        if (size >= 0) { files.push_back({p, uint64_t(size)}); bytes += uint64_t(size); }
    }
}
// A game's folder that was put on the console by other means: is all of it there and whole? Looked at once.
enum Found { FINE, DAMAGED, PARTLY };
Found look(const std::string& dir) {
    if (sizeOf(dir + CHECKED) >= 0) return FINE;
    Wanted wanted; if (!whole(dir, &wanted)) return PARTLY;
    uint64_t bytes = 0; for (auto& w : wanted) bytes += uint64_t(std::max<int64_t>(sizeOf(dir + w.first), 0));
    std::vector<std::string> bad; char* piece = static_cast<char*>(memalign(128, PIECE));
    if (piece) {
        Bar bar("Checking the game's files. This is only done once.", bytes);
        for (auto& w : wanted) {
            Sum sum; FILE* f = fopen((dir + w.first).c_str(), "rb"); if (f) setvbuf(f, nullptr, _IONBF, 0);
            for (size_t n; f && (n = fread(piece, 1, PIECE, f)) > 0;) { sum.add(piece, n); bar.add(n); }
            if (f) fclose(f);
            if (!f || sum.value() != w.second) { ps3_log("[import] not as on the disc: %s\n", w.first.c_str()); bad.push_back(w.first); }
        }
    }
    free(piece);
    if (!bad.empty() && !playAnyway(bad)) return DAMAGED;
    mark(dir); return FINE;
}
bool copyGame(const std::string& from, const Wanted& wanted, Content& content) {
    std::vector<std::string>& folders = content.folders; std::vector<File>& files = content.files; uint64_t& bytes = content.bytes;
    list(from, "/sys", folders, files, bytes);  // the rest is known already: asking for each file again takes long on a USB drive
    ps3_log("[import] the game's files are on USB: %u, %u MB\n", unsigned(files.size()), unsigned(bytes >> 20));
    const std::string to = DISC ".part";  // takes its name when all of it is there
    char* piece = static_cast<char*>(memalign(128, PIECE));
    uint64_t part = 0; bool ok = piece != nullptr, fits; std::vector<std::string> bad;
    {
        Bar bar("Copying the game to the console. This is only done once.\nLeave the USB drive plugged in.", bytes);
        settle();  // the window is there before the slow part: a full disk takes long to say how much is free
        for (const File& f : files) part += uint64_t(std::max<int64_t>(sizeOf(to + f.path), 0));  // left by a copy that was cut off: written over
        fits = room() + part >= bytes + SPARE;
        if (fits) { mkdir(to.c_str(), 0777); for (const std::string& f : folders) { mkdir((to + f).c_str(), 0777); show(); } }
        if (fits) for (const File& f : files) {
            Sum sum; if (!(ok = ok && copy({from + f.path, f.size}, to + f.path, piece, bar, sum))) { ps3_log("[import] stopped at %s\n", f.path.c_str()); break; }
            const auto w = wanted.find(f.path); if (w != wanted.end() && w->second != sum.value()) { ps3_log("[import] not as on the disc: %s\n", f.path.c_str()); bad.push_back(f.path); }
        }
    }
    free(piece);
    if (!fits) { enough(bytes - std::min(part, bytes)); return false; }
    if (ok && !bad.empty() && !playAnyway(bad)) return false;
    if (ok) mark(to);
    const std::string old = DISC ".old" + std::to_string(unsigned(ticks() / TICKS)); const bool damaged = kind(DISC) == GOOD;
    if (ok && isFolder(DISC)) rename(DISC, old.c_str());  // not a game that can be played
    ok = ok && !rename(to.c_str(), DISC);
    ps3_log("[import] the game %s\n", ok ? "was copied" : "could not be copied");
    if (ok && damaged) {  // the damaged one, which this copy replaces: only the disc's own files, and the folders that are empty then
        for (const File& f : files) remove((old + f.path).c_str());
        remove((old + CHECKED).c_str()); for (size_t i = folders.size(); i--;) rmdir((old + folders[i]).c_str()); rmdir(old.c_str());
    }
    if (!ok) ask(FAILED, false);
    return ok;
}

}  // namespace

bool import_files() {
    for (;;) {
        const Found here = kind(DISC) == GOOD ? look(DISC) : PARTLY; if (here == FINE) break;
        std::string from; bool image = false, part = false; Kind k = kind(DISC); const bool there = k == GOOD; if (there) k = NONE;
        std::vector<std::string> all;
        {
        Wait wait("Looking for the game on the USB drive.");
        ps3_log("[import] looking for the game on USB (screen %d)\n", int(screen())); all = drives();
        // near the top of the drive first: it may hold whole PS3 games too, with more folders than are looked into
        for (int depth = 0; depth <= 4 && k != GOOD; depth++) for (const std::string& d : all) { int left = 1500; const Kind n = search(d, depth, left, &from, &image); if (n != NONE) k = n; if (n == GOOD) break; }
        }
        if (k == GOOD) {
            ps3_log("[import] the game is at %s\n", from.c_str());
            Wanted wanted; Content content; part = !whole(from, &wanted, &content); if (!part && copyGame(from, wanted, content)) continue;
        }
        else ps3_log("[import] no game (%d%s)\n", int(k), image ? ", but a disc image" : "");
        const char* const why = part ? "Some of the game's files on the USB drive are missing or not complete.\n\nExtract the disc again with Dolphin and copy the whole folder.\n\nLook again?"
            : k == GOOD ? "Try to copy the game again?"
            : there && k == NONE ? "Some of the game's files on the console are missing or damaged.\n\nExtract your own disc again with Dolphin on a computer, copy the whole folder to a USB drive and plug it in.\n\nLook again?"
            : k == OTHER ? "This is another version of the game. It needs the US version, revision 0.\n\nDolphin shows both in the game's properties: North America, Revision 0.\n\nLook again?"
            : image ? "This disc image has to be extracted first.\n\nIn Dolphin on a computer: right-click the game, Properties, Filesystem, then right-click the disc and extract all of it. Copy that folder to the USB drive.\n\nLook again?"
            : all.empty() ? "No USB drive was found.\n\nThe PS3 only reads drives formatted as FAT32. Copy the folder with your own disc (US version, extracted with Dolphin) to one and plug it in.\n\nLook again?"
            : "The game's files were not found.\n\nExtract your own disc (US version) with Dolphin on a computer, copy that folder to a USB drive and plug it in.\n\nLook again?";
        if (!ask(why, true)) return false;
    }
    return true;
}

// ---- for the player's account (online.h)
bool online_ask(const char* text, bool question) { return ask(text, question); }
void online_wait(const char* text, void (*work)(void*), void* with) {
    struct Job { void (*work)(void*); void* with; volatile bool done; } job{work, with, false};
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 << 10); pthread_t t;
    const bool on = !pthread_create(&t, &a, [](void* p) -> void* { Job& j = *static_cast<Job*>(p); j.work(j.with); j.done = true; return nullptr; }, &job);
    if (!on) { work(with); return; }
    { Wait wait(text); while (!job.done) { if (screen()) show(); else usleep(16000); } }
    pthread_join(t, nullptr);
}
bool online_type(const char* title, char* text, uint32_t size, bool secret) {
    if (!screen()) return false;
    static u16 head[128], now[260], got[260]; auto wide = [](u16* to, const char* s, size_t most) { size_t n = 0; for (; s[n] && n < most - 1; n++) to[n] = static_cast<unsigned char>(s[n]); to[n] = 0; };
    wide(head, title, 128); wide(now, text, 260); memset(got, 0, sizeof got);
    sys_mem_container_t room; if (sysMemContainerCreate(&room, 8u << 20)) { ps3_log("[import] no memory for the keyboard\n"); return false; }
    oskParam p{}; p.allowedPanels = secret ? OSK_PANEL_TYPE_PASSWORD : OSK_PANEL_TYPE_ALPHABET | OSK_PANEL_TYPE_NUMERAL | OSK_PANEL_TYPE_ENGLISH; p.firstViewPanel = secret ? OSK_PANEL_TYPE_PASSWORD : OSK_PANEL_TYPE_ALPHABET;
    p.prohibitFlags = OSK_PROHIBIT_RETURN; oskSetLayoutMode(OSK_LAYOUTMODE_HORIZONTAL_ALIGN_CENTER | OSK_LAYOUTMODE_VERTICAL_ALIGN_CENTER);
    oskInputFieldInfo f{}; f.message = head; f.startText = now; f.maxLength = s32(std::min<uint32_t>(size - 1, 256));
    s_keyboard = 1; s32 e = -1; for (int i = 0; i < 120 && (e = oskLoadAsync(room, &p, &f)); i++) show();
    bool ok = false;
    if (e) ps3_log("[import] no keyboard: %x\n", unsigned(e));
    else {
        while (s_keyboard == 1) show();
        oskCallbackReturnParam r{}; r.res = OSK_OK; r.len = 256; r.str = got; if (s_keyboard == 2) { oskUnloadAsync(&r); while (s_keyboard != 3) show(); }
        ok = r.res == OSK_OK || r.res == OSK_NO_TEXT;
        if (ok) { size_t n = 0; if (r.res == OSK_OK) for (; got[n] && n < size - 1; n++) text[n] = got[n] < 256 ? char(got[n]) : '?'; text[n] = 0; }
    }
    settle(); sysMemContainerDestroy(room); memset(now, 0, sizeof now); memset(got, 0, sizeof got); return ok;
}

// ---- packs
namespace {
#define PACKS PS3_USRDIR "/pack"
struct Piece { std::string path; uint64_t size; uint32_t sum; };
std::vector<std::string> split(const char* line) {
    std::vector<std::string> out(1); for (; *line && *line != '\n' && *line != '\r'; line++) if (*line == '|') out.emplace_back(); else out.back() += *line;
    return out;
}
std::vector<Piece> pieces(const std::string& list) {
    std::vector<Piece> out; char line[512]; FILE* f = fopen((PS3_USRDIR "/" + list).c_str(), "r"); if (!f) return out;
    while (fgets(line, sizeof line, f)) { const auto w = split(line); if (w.size() == 3) out.push_back({w[0], strtoull(w[1].c_str(), nullptr, 10), uint32_t(strtoul(w[2].c_str(), nullptr, 16))}); }
    fclose(f); return out;
}
std::string checked(const Version& v) { return PACKS "/" + v.list + ".checked"; }
std::string begun(const Version& v) { return PACKS "/" + v.list + ".part"; }  // how far a download has come
// The folder on a drive that holds the first file of the list
bool find(const std::string& dir, int depth, int& left, const std::string& first, std::string* found) {
    if (sizeOf(dir + first) >= 0) { *found = dir; return true; }
    if (depth <= 0 || left-- <= 0) return false;
    for (const std::string& n : names(dir)) { alive(); if (isFolder(dir + "/" + n) && find(dir + "/" + n, depth - 1, left, first, found)) return true; }
    return false;
}
void folders(const std::string& root, const std::string& path) { for (size_t i = 1; (i = path.find('/', i)) != std::string::npos; i++) mkdir((root + path.substr(0, i)).c_str(), 0777); }
// Every file of the pack at its size and with its check number, on the console already (from is empty) or copied from a drive
bool take(const Version& v, const std::vector<Piece>& all, const std::string& from) {
    uint64_t bytes = 0, there = 0; for (const Piece& p : all) { bytes += p.size; there += uint64_t(std::max<int64_t>(sizeOf(PACKS + p.path), 0)); }
    if (!from.empty() && room() + there < bytes + SPARE) { enough(bytes - std::min(there, bytes)); return false; }
    char* piece = static_cast<char*>(memalign(128, PIECE)); if (!piece) return false;
    std::string bad; bool ok = true;
    {
        const std::string say = from.empty() ? "Checking the files of " + v.name + ". This is only done once." : "Copying " + v.name + " to the console. This is only done once.\nLeave the USB drive plugged in.";
        Bar bar(say.c_str(), bytes); if (!from.empty()) mkdir(PACKS, 0777);
        for (const Piece& p : all) {
            Sum sum;
            if (from.empty()) {
                FILE* f = fopen((PACKS + p.path).c_str(), "rb"); if (f) setvbuf(f, nullptr, _IONBF, 0);
                for (size_t n; f && (n = fread(piece, 1, PIECE, f)) > 0;) { sum.add(piece, n); bar.add(n); }
                if (f) fclose(f); else { bad = p.path; break; }
            } else {
                if (sizeOf(from + p.path) != int64_t(p.size)) { bad = p.path; break; }  // before anything is written over
                folders(PACKS, p.path);
                if (!(ok = copy({from + p.path, p.size}, PACKS + p.path, piece, bar, sum))) break;
            }
            if (sum.value() != p.sum) { bad = p.path; break; }
        }
    }
    free(piece);
    ps3_log("[import] the pack: %s %s\n", ok && bad.empty() ? "whole" : ok ? "not the one this is made for:" : "could not be copied", bad.c_str());
    if (!ok) ask(FAILED, false);
    else if (!bad.empty() && !from.empty()) ask(("This is another version of " + v.name + ", or a file is damaged:\n\n" + bad.substr(0, 80) + "\n\nThis program needs: " + v.about).c_str(), false);
    ok = ok && bad.empty(); if (ok) { if (FILE* f = fopen(checked(v).c_str(), "w")) fclose(f); unlink(begun(v).c_str()); }
    return ok;
}
// From the internet: the pack's own zip, taken apart as it comes in. What is cut off goes on after the last whole file.
struct Coming : Unzip {
    std::map<std::string, uint64_t> list; std::string part, now; std::vector<uint8_t> file; uint64_t noted;
    volatile uint64_t all = 0, come; volatile bool stop = false, over = false; bool started = false; int error = 0; std::string url;
    explicit Coming(uint64_t from) : Unzip(from), noted(from), come(from) {}
    bool wanted(const std::string& p, uint32_t size) override { const auto i = list.find(p); if (i == list.end() || i->second != size) return false; now = p; file.clear(); file.reserve(size); return true; }
    bool data(const uint8_t* p, size_t n) override { file.insert(file.end(), p, p + n); return true; }
    bool whole() override {
        folders(PACKS, now); FILE* f = fopen((PACKS + now).c_str(), "wb"); if (!f) return false; setvbuf(f, nullptr, _IONBF, 0);
        const bool ok = file.empty() || fwrite(file.data(), 1, file.size(), f) == file.size(); return !fclose(f) && ok;
    }
    void note() { if (safe != noted) if (FILE* f = fopen(part.c_str(), "w")) { fprintf(f, "%llu\n", (unsigned long long)safe); fclose(f); noted = safe; } }
    static bool got(void* with, const uint8_t* p, uint32_t n, uint64_t all) {
        Coming& c = *static_cast<Coming*>(with); if (all) c.all = all;
        if (c.stop || !c.feed(p, n) || c.done) return false;
        c.come = c.at; if (c.safe > c.noted + (4u << 20)) c.note();
        return true;
    }
};
// A few tries without asking, as long as something comes: a zip begun again starts at the last whole file
Coming* attempt(Coming* c) {
    c->error = online_fetch(c->url.c_str(), PS3_USRDIR "/net/Sys/ca.pem", c->at, Coming::got, c); c->note(); return c;
}
enum Fetched { ALL, STOPPED, CUT, NO_GOOD, NO_ROOM };
Fetched fetch(const Version& v, const std::vector<Piece>& all) {
    mkdir(PACKS, 0777); uint64_t from = 0, need = 0, size = 0; if (FILE* f = fopen(begun(v).c_str(), "r")) { unsigned long long n = 0; if (fscanf(f, "%llu", &n) == 1) from = n; fclose(f); }
    for (const Piece& p : all) if (!from || sizeOf(PACKS + p.path) != int64_t(p.size)) need += p.size;
    if (!enough(need)) return NO_ROOM;
    int empty = 0;
    for (;;) {
        Coming c(from); c.part = begun(v); c.url = v.url; for (const Piece& p : all) c.list[p.path] = p.size;
        if (!from) if (FILE* f = fopen(c.part.c_str(), "w")) { fprintf(f, "0\n"); fclose(f); }
        pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 << 10); pthread_t t;
        if (pthread_create(&t, &a, [](void* p) -> void* { Coming& c = *static_cast<Coming*>(p); attempt(&c); c.over = true; return nullptr; }, &c)) return CUT;
        show(); s_answer = 0; const std::string say = "Downloading " + v.name + ". This is only done once.\n\nYou can stop with the Back button and go on later.";
        const bool open = window(msgType(MSG_DIALOG_MUTE_ON | MSG_DIALOG_SINGLE_PROGRESSBAR), say.c_str(), answered); int at = 0; uint64_t second = 0; const uint64_t began = ticks(), was = from;
        while (!c.over) {
            show(); if (open && s_answer) c.stop = true;
            if (c.all) size = c.all;
            if (!size || ticks() - second < TICKS) continue;
            second = ticks(); const uint64_t come = c.come; const int percent = int(std::min<uint64_t>(come * 100 / size, 100)); char line[64]; const unsigned speed = unsigned((come - was) * TICKS / std::max<uint64_t>(ticks() - began, 1) >> 10);
            if (speed) { const unsigned left = unsigned((size - come) / 1024 / speed / 60) + 1; snprintf(line, sizeof line, "%u of %u MB, about %u min left", unsigned(come >> 20), unsigned(size >> 20), left); } else snprintf(line, sizeof line, "%u of %u MB", unsigned(come >> 20), unsigned(size >> 20));
            if (open && !s_answer) { msgDialogProgressBarSetMsg(MSG_PROGRESSBAR_INDEX0, line); if (percent > at) { msgDialogProgressBarInc(MSG_PROGRESSBAR_INDEX0, percent - at); at = percent; } }
        }
        pthread_join(t, nullptr); if (open && !s_answer) msgDialogAbort(); settle();
        ps3_log("[import] downloaded to %llu of %llu in %u s: %d %s\n", (unsigned long long)c.safe, (unsigned long long)size, unsigned((ticks() - began) / TICKS), c.error, c.wrong.c_str());
        if (c.done) return ALL;
        if (!c.wrong.empty()) return NO_GOOD;
        if (c.stop) return STOPPED;
        empty = c.safe > from ? 0 : empty + 1; from = c.safe; if (empty == 3) return CUT;
        for (int i = 0; i < 120; i++) show();
    }
}
std::vector<Version> listed() {
    std::vector<Version> out; char line[512]; FILE* f = fopen(PS3_USRDIR "/versions.txt", "r"); if (!f) return out;
    while (fgets(line, sizeof line, f)) { const auto w = split(line); if (w.size() >= 4) { Version v; v.program = w[0]; v.list = w[1]; v.name = w[2]; v.about = w[3]; if (w.size() > 5) v.song = w[5]; if (w.size() > 6) v.url = w[6]; if (w.size() > 7) v.tune = w[7]; v.here = w[0].empty(); out.push_back(v); } }
    fclose(f); return out;
}
}
bool import_fetch() {
    const char* const asked = PS3_USRDIR "/data/fetch.txt"; FILE* f = fopen(asked, "r"); if (!f) return true;
    int k = -1; const bool read = fscanf(f, "%d", &k) == 1; fclose(f); unlink(asked);
    const std::vector<Version> all = listed(); if (!read || k < 0 || k >= int(all.size()) || !online_fetch) return true;
    const Version& v = all[size_t(k)]; const std::vector<Piece> list = pieces(v.list); if (sizeOf(checked(v)) >= 0 || list.empty()) return true;
    if (!ask((v.name + (sizeOf(begun(v)) >= 0 ? " is not all here yet.\n\nGo on with the download?" : " can be downloaded now, from the makers' own page. It is about 2 GB and may take a while.\n\nIt can also be copied from a USB drive.\n\nDownload it?")).c_str(), true)) return false;
    for (;;) {
        while (!online_connected()) if (!ask("This console is not connected to the internet.\n\nConnect it in its network settings.\n\nLook again?", true)) return false;
        const Fetched r = fetch(v, list); if (r == STOPPED || r == NO_ROOM) return false;
        if (r == ALL) { if (take(v, list, "")) return true; unlink(begun(v).c_str()); }
        else if (r == NO_GOOD) unlink(begun(v).c_str());
        if (!ask(r == CUT ? "The connection was lost. What has come in so far is kept.\n\nGo on?" : "The download is damaged and has to start again. If that happens more than once, copy the files from a USB drive.\n\nTry again?", true)) return false;
    }
}
std::vector<Version> import_versions() {
    std::vector<Version> out = listed();
    for (Version& v : out) if (!v.here && sizeOf(PS3_USRDIR "/" + v.program) > 0) {
        if (sizeOf(checked(v)) >= 0) { v.here = true; continue; }
        const std::vector<Piece> all = pieces(v.list); if (all.empty()) continue;
        v.get = !v.url.empty() && sizeOf(PS3_USRDIR "/net/Sys/ca.pem") > 0;
        if (sizeOf(begun(v)) < 0 && sizeOf(PACKS + all[0].path) == int64_t(all[0].size) && take(v, all, "")) { v.here = true; continue; }
        std::string from; for (const std::string& d : drives()) { int left = 400; if (find(d, 2, left, all[0].path, &from)) break; }
        if (!from.empty() && ask((v.name + " is on the USB drive.\n\nCopy it to the console?").c_str(), true)) v.here = take(v, all, from);
    }
    return out;
}
