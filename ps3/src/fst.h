// The list of a disc's files with a pack's in it: those that stand in for one of the disc's, and new ones. Read from lines
// "path on the disc|path in the pack|size", made on the computer from the pack's Riivolution file (tools/pack_map.py).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <strings.h>
#include <vector>
#include "game_image.h"

namespace fst {
struct Node { std::string name; bool folder; uint32_t from, size; std::vector<uint32_t> in; };
struct File { std::string disc, host; uint32_t size; };
struct Tree {
    std::vector<Node> all;
    bool read(const uint8_t* d, uint32_t n) {
        if (n < 12) return false; const uint32_t count = game::be32(d + 8); if (!count || count > n / 12) return false;
        all.assign(1, {"", true, 0, 0, {}}); std::vector<std::pair<uint32_t, uint32_t>> in{{count, 0}};
        for (uint32_t i = 1; i < count; i++) {
            while (in.size() > 1 && i >= in.back().first) in.pop_back();
            const uint8_t* e = d + 12 * i; const uint32_t w = game::be32(e), name = 12 * count + (w & 0xFFFFFF); if (name >= n || !memchr(d + name, 0, n - name)) return false;
            const uint32_t me = uint32_t(all.size()); all.push_back({reinterpret_cast<const char*>(d + name), (w >> 24) != 0, game::be32(e + 4), game::be32(e + 8), {}}); all[in.back().second].in.push_back(me);
            if (w >> 24) { if (game::be32(e + 8) <= i || game::be32(e + 8) > in.back().first) return false; in.push_back({game::be32(e + 8), me}); }
        }
        return true;
    }
    uint32_t child(uint32_t at, const std::string& name, bool folder) {
        for (uint32_t k : all[at].in) if (all[k].folder == folder && !strcasecmp(all[k].name.c_str(), name.c_str())) return k;
        const uint32_t k = uint32_t(all.size()); all.push_back({name, folder, 0, 0, {}}); all[at].in.push_back(k); return k;
    }
    // Puts the pack's in, each behind everything else on the disc (counted in fours, as the list does). where: which file lies where
    bool put(const std::vector<File>& files, std::map<uint32_t, std::string>& where) {
        uint64_t next = 0; for (auto& x : all) if (!x.folder) next = std::max<uint64_t>(next, x.from + (uint64_t(x.size) + 3) / 4);
        next = (next + 0x3FFF) & ~0x1FFFull;
        for (auto& f : files) {
            uint32_t at = 0; size_t p = f.disc[0] == '/'; for (size_t e; (e = f.disc.find('/', p)) != std::string::npos; p = e + 1) if (e > p) at = child(at, f.disc.substr(p, e - p), true);
            if (p >= f.disc.size() || next > 0xFFFFFFFFull) return false; const uint32_t k = child(at, f.disc.substr(p), false);
            all[k].from = uint32_t(next); all[k].size = f.size; if (f.size) { where[uint32_t(next)] = f.host; next += ((uint64_t(f.size) + 0x7FFF) & ~0x7FFFull) / 4; }
        }
        return true;
    }
    // 0: no room
    uint32_t write(uint8_t* d, uint32_t room) const {
        uint32_t names = 0; for (auto& x : all) names += uint32_t(x.name.size()) + 1; const uint32_t count = uint32_t(all.size()), n = 12 * count + names; if (n > room) return 0;
        memset(d, 0, n); uint32_t i = 0, name = 0; each(0, 0, d, i, name, count); return n;
    }
private:
    void each(uint32_t k, uint32_t above, uint8_t* d, uint32_t& i, uint32_t& name, uint32_t count) const {
        const Node& x = all[k]; const uint32_t me = i++; uint8_t* e = d + 12 * me; game::put32(e, uint32_t(x.folder) << 24 | (k ? name : 0));
        if (k) { memcpy(d + 12 * count + name, x.name.c_str(), x.name.size() + 1); name += uint32_t(x.name.size()) + 1; }
        if (!x.folder) { game::put32(e + 4, x.from); game::put32(e + 8, x.size); return; }
        for (uint32_t c : x.in) each(c, me, d, i, name, count);
        game::put32(e + 4, above); game::put32(e + 8, i);
    }
};
}
