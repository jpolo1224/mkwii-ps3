#include "unzip.h"
#include <algorithm>
namespace { uint32_t lo(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; } uint32_t half(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; } }
bool Unzip::end() {
    in = false; if (out != size || (method == 8 && !over)) return stop("a file is not complete"); if (crc != sum) return stop("a file is damaged");
    if (take && !whole()) return stop("a file could not be written");
    safe = at; return true;
}
bool Unzip::feed(const uint8_t* p, size_t n) {
    static uint8_t room[1 << 16];
    while (n && !done) {
        if (!in) {  // what is in front of a file: 30 bytes, its name, and more
            const size_t need = head.size() < 30 ? 30 : 30 + half(&head[26]) + half(&head[28]), k = std::min(n, need - head.size());
            head.insert(head.end(), p, p + k); p += k; n -= k; at += k;
            if (head.size() >= 4 && lo(&head[0]) == 0x02014B50u) { done = true; return true; }  // the list at the end
            if (head.size() >= 4 && lo(&head[0]) != 0x04034B50u) return stop("this is not the zip it should be");
            if (head.size() < 30 || head.size() < 30 + half(&head[26]) + half(&head[28])) continue;
            method = half(&head[8]); sum = lo(&head[14]); left = lo(&head[18]); size = lo(&head[22]);
            if ((half(&head[6]) & 9) || (method && method != 8) || left == ~0u || size == ~0u) return stop("this kind of zip is not known");
            std::string name(reinterpret_cast<char*>(&head[30]), half(&head[26])); const size_t s = name.find('/'); head.clear();
            // (some zips have a folder around it all)
            take = s != std::string::npos && name.back() != '/' && (wanted("/" + name, size) || wanted(name.substr(s), size)); in = true; out = crc = 0; over = false;
            if (method == 8) { if ((zlib ? inflateReset(&z) : inflateInit2(&z, -15)) != Z_OK) return stop("not enough memory"); zlib = true; }
            if (!left && !end()) return false;
            continue;
        }
        const uint32_t k = uint32_t(std::min<size_t>(n, left));
        if (!method) { if (!give(p, k)) return false; }
        else if (take) {
            z.next_in = const_cast<Bytef*>(p); z.avail_in = k;
            while (!over) {
                z.next_out = room; z.avail_out = sizeof room; const int r = inflate(&z, Z_NO_FLUSH);
                if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) return stop("a file is damaged");
                if (!give(room, sizeof room - z.avail_out)) return false;
                if (r == Z_STREAM_END) over = true; else if (z.avail_out) break;
            }
        }
        p += k; n -= k; at += k; left -= k;
        if (!left) { if (take) { if (!end()) return false; } else { in = false; safe = at; } }
    }
    return true;
}
