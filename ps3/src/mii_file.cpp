// The Miis' numbers and their file. Knows nothing of the console, so tools/check/miis.cpp runs it on a computer.
#include "miis.h"
#include <cstring>
const MiiField MII_FIELD[MI_COUNT] = {
    {0, 2, 14, 1, 1}, {0, 2, 10, 4, 12}, {0, 2, 5, 5, 31}, {0, 2, 1, 4, 11}, {0, 2, 0, 1, 1}, {0x16, 1, 0, 7, 127}, {0x17, 1, 0, 7, 127},
    {0x20, 2, 13, 3, 7}, {0x20, 2, 10, 3, 5}, {0x20, 2, 6, 4, 11}, {0x20, 2, 2, 1, 1}, {0x22, 2, 9, 7, 71}, {0x22, 2, 6, 3, 7}, {0x22, 2, 5, 1, 1},
    {0x24, 4, 27, 5, 23}, {0x24, 4, 22, 4, 11}, {0x24, 4, 13, 3, 7}, {0x24, 4, 9, 4, 8}, {0x24, 4, 4, 5, 18}, {0x24, 4, 0, 4, 12},
    {0x28, 4, 26, 6, 47}, {0x28, 4, 21, 3, 7}, {0x28, 4, 16, 5, 18}, {0x28, 4, 13, 3, 5}, {0x28, 4, 9, 3, 7}, {0x28, 4, 5, 4, 12},
    {0x2C, 2, 12, 4, 11}, {0x2C, 2, 8, 4, 8}, {0x2C, 2, 3, 5, 18}, {0x2E, 2, 11, 5, 23}, {0x2E, 2, 9, 2, 2}, {0x2E, 2, 5, 4, 8}, {0x2E, 2, 0, 5, 18},
    {0x30, 2, 12, 4, 8}, {0x30, 2, 9, 3, 5}, {0x30, 2, 5, 3, 7}, {0x30, 2, 0, 5, 20},
    {0x32, 2, 14, 2, 3}, {0x32, 2, 12, 2, 3}, {0x32, 2, 9, 3, 7}, {0x32, 2, 5, 4, 8}, {0x32, 2, 0, 5, 16}, {0x34, 2, 15, 1, 1}, {0x34, 2, 11, 4, 8}, {0x34, 2, 6, 5, 30}, {0x34, 2, 1, 5, 16}};
static uint32_t number(const uint8_t* p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
int mii_get(const Mii& m, int i) { const MiiField& f = MII_FIELD[i]; return int(number(m.b + f.at, f.bytes) >> f.shift & ((1u << f.bits) - 1)); }
void mii_set(Mii& m, int i, int v) {
    const MiiField& f = MII_FIELD[i]; const uint32_t mask = ((1u << f.bits) - 1) << f.shift; uint32_t w = (number(m.b + f.at, f.bytes) & ~mask) | (uint32_t(v) << f.shift & mask);
    for (int k = f.bytes; k--; w >>= 8) m.b[f.at + k] = uint8_t(w);
}
bool mii_there(const Mii& m) { for (int i = 0x18; i < 0x20; i++) if (m.b[i]) return true; return false; }
bool mii_ok(const Mii& m) {
    if (!mii_there(m) || m.b[0] >> 7 || (!m.b[2] && !m.b[3])) return false;
    for (int i = 0; i < MI_COUNT; i++) if (mii_get(m, i) > MII_FIELD[i].most) return false;
    static const uint8_t days[13] = {31, 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; if (mii_get(m, MI_DAY) > days[mii_get(m, MI_MONTH)]) return false;
    return !(m.b[0x16] >> 7) && !(m.b[0x17] >> 7);
}
std::string mii_name(const Mii& m) {
    std::string s; for (int i = 0; i < 10; i++) { const unsigned c = unsigned(m.b[2 + 2 * i]) << 8 | m.b[3 + 2 * i]; if (!c) break; s += c >= 32 && c < 127 ? char(c) : '?'; } return s;
}
void mii_rename(Mii& m, const char* name) { std::memset(m.b + 2, 0, 20); for (int i = 0; i < 10 && name[i]; i++) m.b[3 + 2 * i] = uint8_t(name[i]); }
Mii mii_new(uint32_t seconds, const uint8_t mac[6]) {
    // the first of the six the game itself has ready
    static const uint8_t plain[MII] = {0x00, 0x08, 0, 'M', 0, 'i', 0, 'i', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x40, 0x40, 0, 0, 0, 0, 0, 0, 0, 0,
        0x10, 0x04, 0x88, 0x00, 0x31, 0x80, 0x08, 0xa2, 0x08, 0x8c, 0x08, 0x58, 0x14, 0x4a, 0xb8, 0x8d, 0x00, 0x8a, 0x00, 0x8a, 0x25, 0x04};
    Mii m; std::memcpy(m.b, plain, MII);
    const uint32_t id = 0x80000000u | (seconds / 4 & 0x1FFFFFFFu); for (int i = 0; i < 4; i++) m.b[0x18 + i] = uint8_t(id >> (24 - 8 * i));
    m.b[0x1C] = uint8_t(mac[0] + mac[1] + mac[2]); m.b[0x1D] = mac[3]; m.b[0x1E] = mac[4]; m.b[0x1F] = mac[5]; return m;
}
uint16_t mii_sum(const uint8_t* p, size_t n) { uint32_t c = 0; while (n--) { c ^= uint32_t(*p++) << 8; for (int i = 0; i < 8; i++) c = c & 0x8000 ? c << 1 ^ 0x1021 : c << 1; c &= 0xFFFF; } return uint16_t(c); }
void mii_seal(std::vector<uint8_t>& f) { const uint16_t c = mii_sum(f.data(), MII_FILE - 2); f[MII_FILE - 2] = uint8_t(c >> 8); f[MII_FILE - 1] = uint8_t(c); }
std::vector<uint8_t> mii_empty_file() {  // as the game makes one (800cb9f0)
    std::vector<uint8_t> f(MII_FILE, 0); std::memcpy(&f[0], "RNOD", 4); f[7404] = 0x80; std::memcpy(&f[7424], "RNHD", 4); std::memset(&f[7428], 0xFF, 4);
    for (size_t i = 0; i < 10000; i++) { uint8_t* const e = &f[7432 + 12 * i]; e[8] = 0x7F; e[9] = 0xFF; e[10] = 0x7F; e[11] = 0xFF; }
    mii_seal(f); return f;
}
bool mii_file_ok(const std::vector<uint8_t>& f) { return f.size() >= MII_FILE && !std::memcmp(f.data(), "RNOD", 4) && !std::memcmp(&f[7424], "RNHD", 4) && !mii_sum(f.data(), MII_FILE); }
Mii mii_at(const std::vector<uint8_t>& f, size_t i) { Mii m; std::memcpy(m.b, &f[4 + MII * i], MII); return m; }
void mii_put(std::vector<uint8_t>& f, size_t i, const Mii& m) { std::memcpy(&f[4 + MII * i], m.b, MII); }
int mii_add(std::vector<uint8_t>& f, const Mii& m) {
    int free = -1; for (size_t i = 0; i < MIIS; i++) { const Mii o = mii_at(f, i); if (!mii_there(o)) { if (free < 0) free = int(i); } else if (!std::memcmp(o.b + 0x18, m.b + 0x18, 8)) return -2; }
    if (free >= 0) mii_put(f, size_t(free), m); return free;
}
