// The Miis on the console: their file, the ones on a USB drive, and the game that runs
#include "miis.h"
#include "ps3_runtime.h"
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
namespace {
#define FACES PS3_USRDIR "/nand/shared2/menu/FaceLib"
const char* const FILE_AT = FACES "/RFL_DB.dat";
constexpr uint32_t MANAGER = 0x80381F18u;  // RFL::iGetDBManager reads it (800bc340)
constexpr uint32_t LISTS = 0x809B8F50u;    // MiiManager::CreateInstance keeps it there (80522788)
std::vector<uint8_t> s_file;
bool read(const std::string& p, std::vector<uint8_t>& to, size_t most) {
    FILE* f = fopen(p.c_str(), "rb"); if (!f) return false;
    to.resize(most); to.resize(fread(to.data(), 1, most, f)); fclose(f); return !to.empty();
}
bool write() {
    mii_seal(s_file); const std::string part = std::string(FILE_AT) + ".part"; FILE* f = fopen(part.c_str(), "wb"); if (!f) return false;
    bool ok = fwrite(s_file.data(), 1, s_file.size(), f) == s_file.size(); if (fclose(f)) ok = false; if (!ok) { remove(part.c_str()); return false; }
    remove(FILE_AT); return !rename(part.c_str(), FILE_AT);
}
// The database the game holds in its memory, once it has one
uint8_t* running() {
    const uint32_t m = *reinterpret_cast<const volatile uint32_t*>(uintptr_t(MANAGER)); if (m < 0x80000000u || m >= 0x94000000u - 64 || (m >= 0x81800000u && m < 0x90000000u)) return nullptr;
    uint32_t p; std::memcpy(&p, reinterpret_cast<const void*>(uintptr_t(m + 16)), 4); if (p < 0x80000000u || p >= 0x94000000u - MII_FILE || (p >= 0x81800000u - MII_FILE && p < 0x90000000u)) return nullptr;
    uint8_t* const d = reinterpret_cast<uint8_t*>(uintptr_t(p)); return !std::memcmp(d, "RNOD", 4) && !std::memcmp(d + 7424, "RNHD", 4) ? d : nullptr;
}
struct Found { int fresh = 0, same = 0, other = 0; bool full = false; };
void take(Mii m, Found& n) {
    if (!mii_ok(m)) { n.other++; return; }
    m.b[0x18] |= 0x80;  // without it the game takes one for a special Mii, and throws it out of its list
    const int at = mii_add(s_file, m); if (at >= 0) n.fresh++; else if (at == -2) n.same++; else n.full = true;
}
void takeFile(const std::string& p, Found& n) {
    std::vector<uint8_t> f; if (!read(p, f, MII_FILE)) return;
    if (f.size() >= 7424 && !std::memcmp(f.data(), "RNOD", 4)) { for (size_t i = 0; i < MIIS; i++) { const Mii m = mii_at(f, i); if (mii_there(m)) take(m, n); } return; }
    if (f.size() < MII) { n.other++; return; }
    Mii m; std::memcpy(m.b, f.data(), MII); take(m, n);
}
void takeFolder(const std::string& d, Found& n) {
    DIR* const o = opendir(d.c_str()); if (!o) return; std::vector<std::string> all; while (dirent* e = readdir(o)) if (e->d_name[0] != '.') all.push_back(e->d_name); closedir(o);
    for (const std::string& s : all) { struct stat st; const std::string p = d + "/" + s; if (!stat(p.c_str(), &st) && !S_ISDIR(st.st_mode)) takeFile(p, n); }
}
}
void miis_start() {
    for (const char* d : {PS3_USRDIR "/nand/shared2", PS3_USRDIR "/nand/shared2/menu", FACES}) mkdir(d, 0777);
    if (!read(FILE_AT, s_file, MII_FILE) || !mii_file_ok(s_file)) {
        if (!s_file.empty()) { rename(FILE_AT, FACES "/RFL_DB.old"); ps3_log("[mii] the file was damaged: a new one is made, the old one is RFL_DB.old\n"); }
        s_file = mii_empty_file(); write();
    }
    Found n; takeFolder(PS3_USRDIR "/miis", n); if (n.fresh) write();
    int all = 0; for (size_t i = 0; i < MIIS; i++) all += mii_there(mii_at(s_file, i)); ps3_log("[mii] %d, %d of them new\n", all, n.fresh);
}
int miis_fetch(char* says, size_t size) {
    Found n; bool drive = false;
    for (int i = 0; i < 8; i++) {
        char d[32]; snprintf(d, sizeof d, "/dev_usb%03d", i); struct stat st; if (stat(d, &st) || !S_ISDIR(st.st_mode)) continue; drive = true; const std::string s = d;
        for (const char* f : {"/miis", "/Miis", "/MIIS"}) { const int before = n.fresh + n.same + n.other; takeFolder(s + f, n); if (n.fresh + n.same + n.other != before) break; }  // a USB drive does not tell them apart
        takeFile(s + "/RFL_DB.dat", n); takeFile(s + "/shared2/menu/FaceLib/RFL_DB.dat", n);
    }
    if (n.fresh) miis_keep();
    if (!drive) snprintf(says, size, "There is no USB drive.");
    else if (n.fresh) snprintf(says, size, "%d Mii%s added.%s", n.fresh, n.fresh > 1 ? "s" : "", n.full ? " There is no room for more." : "");
    else if (n.full) snprintf(says, size, "There is no room: 100 Miis are the most.");
    else if (n.same) snprintf(says, size, "The Miis on the USB drive are here already.");
    else if (n.other) snprintf(says, size, "Those files are not Miis of a Wii.");
    else snprintf(says, size, "Put Mii files in a folder named miis on the USB drive.");
    return n.fresh;
}
std::vector<uint8_t>& miis_all() {
    if (const uint8_t* d = running()) { std::vector<uint8_t> now(d, d + MII_FILE); if (!std::memcmp(now.data(), "RNOD", 4)) s_file.swap(now); }  // the game may have changed it
    if (s_file.size() != MII_FILE) s_file = mii_empty_file(); return s_file;
}
bool miis_keep() {
    const bool ok = write(); uint8_t* const d = running(); if (!d) return ok;
    std::memcpy(d, s_file.data(), MII_FILE);
    // The game goes through them once, at its start, for a list of which places are taken, the favourites first (80522e24)
    const uint32_t m = *reinterpret_cast<const volatile uint32_t*>(uintptr_t(LISTS)); if (m < 0x80000000u || m >= 0x94000000u - 776 || (m >= 0x81800000u - 776 && m < 0x90000000u)) return ok;
    uint8_t* const list = reinterpret_cast<uint8_t*>(uintptr_t(m)) + 624; if (list[100] > MIIS) return ok;
    int n = 0; std::memset(list, 0xFF, MIIS);
    for (int turn = 1; turn >= 0; turn--) for (size_t i = 0; i < MIIS; i++) { const Mii x = mii_at(s_file, i); if (mii_there(x) && (x.b[1] & 1) == turn) list[n++] = uint8_t(i); }
    list[100] = uint8_t(n); return ok;
}
