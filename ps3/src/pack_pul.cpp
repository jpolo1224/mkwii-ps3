// A Pulsar pack at work: its code is in this program already, converted (tools/lift, LIFT_PUL). What of it is data goes into
// the game's memory here, as the pack's own loader does it, and its files into the disc's list of files.
#include "fst.h"
#include "menu.h"
#include "net.h"
#include "online.h"
#include "ps3_runtime.h"
#include "pul.h"
#include <cstdio>
#include <dirent.h>
#include <sys/stat.h>

extern "C" void dirty_mark(uint32_t, uint32_t);
#define PACK PS3_USRDIR "/pack"
namespace {
std::vector<uint8_t> s_code; pul::Part s_part; std::map<uint32_t, std::string> s_where;
// What a server for this pack sends before it lets the game on (pul.h: Wfc): its code is in this program, made of wfc.bin
std::vector<uint8_t> s_wfc; pul::Wfc s_what;
void lay() {
    std::vector<uint8_t> d = s_wfc; pul::settle(d.data(), s_what); memset(ram(pul::WFC_AT), 0, pul::WFC_MOST); memcpy(ram(pul::WFC_AT), d.data(), d.size()); ps3_fill_places(pul::WFC_AT, pul::WFC_AT + s_what.size); dirty_mark(pul::WFC_AT, pul::WFC_MOST);
}
std::vector<uint8_t> whole(const char* name) { std::vector<uint8_t> v; if (FILE* f = fopen(name, "rb")) { fseek(f, 0, SEEK_END); v.resize(size_t(ftell(f))); fseek(f, 0, SEEK_SET); if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear(); fclose(f); } return v; }
// Where the converted code is entered, memory holds where it went: that stays, whatever the pack writes there
void change(int which) {
    const bool ok = pul::changes(s_part, pul::BASE, 0x8050BF60u, which, [](uint32_t a, int n, uint32_t v, bool) {
        if (!inRam(a, uint32_t(n)) || ps3_is_place(a & ~3u)) return;
        if (n == 4 && !(a & 3)) at(a) = v; else for (int k = 0; k < n; k++) at<uint8_t>(a + uint32_t(k)) = uint8_t(v >> 8 * (n - 1 - k));
    }, [](uint32_t a, int n) -> uint32_t { uint32_t v = 0; if (inRam(a, uint32_t(n))) for (int k = 0; k < n; k++) v = v << 8 | at<uint8_t>(a + uint32_t(k)); return v; });
    if (!ok) ps3_fatal("%s", "the pack's code is not understood");
}
void sha1(const uint8_t* d, uint64_t n, uint32_t to) {
    uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u}; const auto rol = [](uint32_t x, int k) { return x << k | x >> (32 - k); };
    for (uint64_t o = 0, end = (n + 9 + 63) & ~63ull; o < end; o += 64) {
        uint32_t w[80]; for (int i = 0; i < 16; i++) { w[i] = 0; for (int k = 0; k < 4; k++) { const uint64_t p = o + uint64_t(4 * i + k); w[i] = w[i] << 8 | (p < n ? d[p] : p == n ? 0x80 : p >= end - 8 ? uint8_t(n * 8 >> 8 * (end - 1 - p)) : 0); } }
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], e = h[3], f = h[4];
        for (int i = 0; i < 80; i++) { const uint32_t t = rol(a, 5) + f + w[i] + (i < 20 ? ((b & c) | (~b & e)) + 0x5A827999u : i < 40 ? (b ^ c ^ e) + 0x6ED9EBA1u : i < 60 ? ((b & c) | (b & e) | (c & e)) + 0x8F1BBCDCu : (b ^ c ^ e) + 0xCA62C1D6u); f = e; e = c; c = rol(b, 30); b = a; a = t; }
        h[0] += a; h[1] += b; h[2] += c; h[3] += e; h[4] += f;
    }
    for (int i = 0; i < 5; i++) at(to + 4 * uint32_t(i)) = h[i];
}
std::vector<fst::File> listed() {
    std::vector<fst::File> out; FILE* f = fopen(PS3_USRDIR "/pack1.map", "r"); if (!f) ps3_fatal("%s", "the list of the pack's files is not there");
    char l[600]; while (fgets(l, sizeof l, f)) { char *a = strchr(l, '|'), *b = a ? strchr(a + 1, '|') : nullptr; if (!b || a == l) continue; *a = *b = 0; out.push_back({l, std::string(PACK) + (a + 1), uint32_t(strtoul(b + 1, nullptr, 10))}); }
    fclose(f); return out;
}
// The player's own files, RetroRewind6/MyStuff, as the pack's Riivolution file has it. On: each stands in for whatever has its name, in
// the folders too, and one that lies as on the disc for that one. Music only: all of them are the sound folder's.
struct Own { std::string path, host; uint32_t size; };
void own(const std::string& in, const std::string& path, std::vector<Own>& out, int deep) {
    DIR* d = opendir(in.c_str()); if (!d) return;
    while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.' || strchr(e->d_name, '|') || out.size() >= 4000) continue; const std::string h = in + "/" + e->d_name; struct stat st; if (stat(h.c_str(), &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (deep < 8) own(h, path + "/" + e->d_name, out, deep + 1); } else if (st.st_size > 0) out.push_back({path + "/" + e->d_name, h, uint32_t(st.st_size)});
    }
    closedir(d);
}
void named(const fst::Tree& t, uint32_t at, const std::string& path, const Own& o, const char* name, std::vector<fst::File>& out) {
    for (uint32_t k : t.all[at].in) { const auto& x = t.all[k]; const std::string p = path + "/" + x.name; if (x.folder) named(t, k, p, o, name, out); else if (!strcasecmp(x.name.c_str(), name) || !strcasecmp(p.c_str(), o.path.c_str())) out.push_back({p, o.host, o.size}); }
}
bool s_own;
bool stuff(fst::Tree& t) {
    std::vector<Own> mine; std::vector<fst::File> files; if (set[S_STUFF]) own(PACK "/RetroRewind6/MyStuff", "", mine, 0);
    for (auto& o : mine) {
        const char* const name = strrchr(o.path.c_str(), '/') + 1; const bool top = name == o.path.c_str() + 1;
        if (set[S_STUFF] == 2) files.push_back({"/sound/strm" + o.path, o.host, o.size}); else named(t, 0, "", o, name, files);
        if (top) for (const char* m : {"title_bg.brstm", "offline_bg.brstm", "wifi_bg.brstm"}) if (!strcasecmp(name, m)) files.push_back({std::string("/sound/strm/") + m, o.host, o.size});
    }
    s_own = !files.empty(); if (!mine.empty()) ps3_log("[pack] My Stuff: %u files, for %u of the game's\n", unsigned(mine.size()), unsigned(files.size()));
    return files.empty() || t.put(files, s_where);
}
}
uint32_t pack_files(uint8_t* list, uint32_t n, uint32_t room) {
    fst::Tree t; const auto files = listed(); if (!t.read(list, n) || !t.put(files, s_where) || !stuff(t)) ps3_fatal("%s", "the disc's list of files is not understood");
    const uint32_t now = t.write(list, room); if (!now) ps3_fatal("%s", "no room for the list of files");
    ps3_log("[pack] %u files of the pack's, a list of %u KB\n", unsigned(files.size()), unsigned(now >> 10)); return now;
}
const char* pack_file(uint32_t from) { const auto it = s_where.find(from); return it == s_where.end() ? nullptr : it->second.c_str(); }
void pack_start() {
    std::string name; for (auto& f : listed()) if (!strcasecmp(f.disc.c_str(), "/Binaries/Code.pul")) name = f.host;
    FILE* f = name.empty() ? nullptr : fopen(name.c_str(), "rb"); if (!f) ps3_fatal("%s", "the pack's code is not there");
    fseek(f, 0, SEEK_END); s_code.resize(size_t(ftell(f))); fseek(f, 0, SEEK_SET); const bool read = fread(s_code.data(), 1, s_code.size(), f) == s_code.size(); fclose(f);
    if (!read || !pul::find(s_code.data(), s_code.size(), 1, s_part) || pul::BASE + s_part.code + s_part.bss > pul::LAST) ps3_fatal("%s", "the pack's code cannot be read");
}
// The game's system heap has given room for the pack (pul.h): what the loader does then
GAME_FUNCTION(0x80004B00, PackComes) {
    if (c.gpr[3] != pul::BASE) ps3_fatal("the pack would lie at %08x", unsigned(c.gpr[3]));
    const uint8_t* const code = s_part.at + 0x20; memcpy(ram(pul::BASE), code, s_part.code); memset(ram(pul::BASE + s_part.code), 0, s_part.bss); sha1(code, s_part.code, 0x800017B0u);
    if (s_own) at<uint8_t>(0x80001200u) = uint8_t(set[S_STUFF]);
    at(0x80005EFCu) = 10;  // Retro Rewind's Riivolution file sets this (and some words to zero, which they are)
    change(1); ps3_fill_places(pul::BASE, pul::BASE + s_part.code); dirty_mark(pul::BASE, s_part.code);
    ps3_log("[pack] its code: %u KB\n", unsigned(s_part.code >> 10));
    if (ps3_is_place(pul::WFC_IN)) {
        s_wfc = whole(PS3_USRDIR "/wfc.bin"); if (!pul::payload(s_wfc.data(), s_wfc.size(), s_what)) ps3_fatal("%s", "wfc.bin is not there");
        lay(); const auto key = whole(PS3_USRDIR "/debug/wfc.key"); if (net_there() && key.size() == 516) { memcpy(ram(0x80409700u), key.data(), 516); ps3_log("[net] the key of the server for tests\n"); }
    }
    return false;
}
// It has come, and the pack has looked at its signature: is it the one this program was made with? (r3: where it is)
GAME_FUNCTION(0x80004B80, WfcComes) {
    const uint8_t* const p = ram(c.gpr[3]); const bool same = !s_wfc.empty() && inRam(c.gpr[3], s_what.size) && !memcmp(p, s_wfc.data(), 16) && !memcmp(p + 0x130, s_wfc.data() + 0x130, s_wfc.size() - 0x130);
    ps3_log("[net] what the server sent: %u bytes, %s\n", unsigned(game::be32(p + 12)), same ? "as this program knows it" : "another version than this program knows"); c.gpr[3] = same ? 0 : uint32_t(-20913); if (!same) return false;
    lay(); pul::patches(s_wfc.data(), s_what, [](uint32_t a, int kind, const uint8_t*, uint32_t v, uint32_t) { if (kind == 6) at(a) = v; return true; }); return false;
}
// The game itself shows a race for three or four at 30 pictures a second, the pack at 60 unless its own settings say 30: too much for a
// PS3 on many tracks, so here the player says (GameScene::SetFramerate, r4: 1 for 30). (+0x28: which scene; 2 is a race.) Whose the four parts of the screen are stands in Racedata.
GAME_FUNCTION(0x80516B10, SetFramerate) {
    const uint32_t race = at(0x809B8F68u); bool half = c.gpr[4] != 0;
    if (!half && !set[S_FOUR] && inRam(c.gpr[3], 0x2C) && at(c.gpr[3] + 0x28) == 2 && inRam(race, 0xB88) && at<uint8_t>(race + 0xB86) < 12) { half = true; ps3_log("[pack] three or four players: 30 pictures a second\n"); }
    at<uint8_t>(0x8029FD00u + 105) = half; at<uint8_t>(at(at(0x80381C48u) + 76) + 8) = half ? 2 : 1; return false;  // all it does
}
void pack_code_came() { change(2); }  // the game has put its module in place
// What the part that gets the pack from the internet asks of us (online.h); there is no playing over the network yet
void online_say(const char* text) { ps3_log("[net] %s\n", text); }
bool online_on() { return false; }
