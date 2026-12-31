// The files of the Wii's mail and downloads (/shared2/wc24), empty, as the console's menu would have left them: the game's
// library does not start without them. No address or number in them is anybody's. Knows nothing of the console.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
namespace {
struct Bytes : std::vector<uint8_t> {
    explicit Bytes(size_t n) : std::vector<uint8_t>(n, 0) {}
    void w(size_t o, uint32_t v) { for (int i = 0; i < 4; i++) (*this)[o + size_t(i)] = uint8_t(v >> (24 - 8 * i)); }
    void s(size_t o, const char* t) { std::memcpy(&(*this)[o], t, strlen(t)); }
};
Bytes box(size_t size, uint32_t most, uint32_t room) {  // the list of the letters in a box: each free place names the next
    Bytes b(size); b.s(0, "WcTf"); b.w(4, 4); b.w(12, most); b.w(0x14, uint32_t(size)); b.w(0x18, 1); b.w(0x1C, 0x80); b.w(0x24, room); std::memset(&b[0x58], '0', 39);
    for (uint32_t i = 1; i < most; i++) b.w(0x0C + 0x80 * i, 0x80 * (i + 1)); return b;
}
Bytes disk(uint32_t room, uint32_t end) { Bytes b(48); b.s(0, "VFF "); b.w(4, 0xFEFF0100u); b.w(8, room); b.w(12, 0x00200000u); b.w(0x20, 0xF0FFFFFFu); b.w(0x24, end); return b; }
Bytes settings() {
    Bytes b(1024); b.s(0, "WcCf"); b.w(4, 8); b.w(8, 0x001B0DFFu); b.w(12, 0x12CFF26Eu); b.w(16, 7); b.w(20, 2); b.s(0x18, "@wii.com");  // made, and registered
    static const char* const at[] = {"account", "check", "receive", "delete", "send"}; for (int i = 0; i < 5; i++) b.s(size_t(0x9C + 0x80 * i), (std::string("http://127.0.0.1/cgi-bin/") + at[i] + ".cgi").c_str());
    uint32_t sum = 0; for (size_t i = 0; i < 1020; i += 4) sum += uint32_t(b[i]) << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]; b.w(1020, sum); return b;
}
Bytes downloads() {
    Bytes b(63488); b.s(0, "WcDl"); b.w(4, 1); b.w(0x10, 0x00200008u); b.w(0x14, 0x00780000u);
    for (uint32_t i = 0; i < 120; i++) b.w(0x800 + 0x200 * i, i << 16 | 0xFF00u); return b;
}
Bytes head(size_t size, const char* name, uint32_t a, uint32_t c) { Bytes b(size); b.s(0, name); b.w(4, a); b.w(8, c); return b; }
}
bool mail_files(const std::string& dir) {  // the folders are there; what is there already stays. True: some were made
    const struct { const char* name; Bytes what; } all[] = {{"/nwc24msg.cfg", settings()}, {"/nwc24msg.cbk", settings()}, {"/nwc24dl.bin", downloads()}, {"/nwc24fl.bin", head(32864, "WcFl", 2, 100)}, {"/nwc24fls.bin", head(12800, "WcFs", 2, 0x150)}, {"/misc.bin", Bytes(1024)},
        {"/mbox/wc24recv.ctl", box(32768, 0xFF, 0x00700000u)}, {"/mbox/wc24send.ctl", box(16384, 0x7F, 0x00200000u)}, {"/mbox/wc24recv.mbx", disk(0x00700000u, 0xFFFF0000u)}, {"/mbox/wc24send.mbx", disk(0x00200000u, 0x0F000000u)}};
    bool made = false;
    for (auto& a : all) { const std::string p = dir + a.name; if (FILE* f = fopen(p.c_str(), "rb")) { fclose(f); continue; } if (FILE* f = fopen(p.c_str(), "wb")) { fwrite(a.what.data(), 1, a.what.size(), f); fclose(f); made = true; } }
    return made;
}
