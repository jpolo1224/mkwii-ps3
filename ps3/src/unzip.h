#pragma once
// A zip taken apart while it comes in, piece by piece, without ever being kept whole. It can begin at any file in it, so what was
// cut off goes on from there. Only plain zips: each file's size in front of it, stored or deflated.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>
class Unzip {
public:
    explicit Unzip(uint64_t from) : at(from), safe(from) { std::memset(&z, 0, sizeof z); }
    virtual ~Unzip() { if (zlib) inflateEnd(&z); }
    Unzip(const Unzip&) = delete; Unzip& operator=(const Unzip&) = delete;
    bool feed(const uint8_t* p, size_t n);   // false: it cannot go on, see `wrong`
    bool done = false;                       // the last file is out
    std::string wrong;
    uint64_t at, safe;                       // how far it is, and where the file after the last whole one begins
protected:
    virtual bool wanted(const std::string& path, uint32_t size) = 0;   // `path`: without the zip's own folder, "/..."
    virtual bool data(const uint8_t* p, size_t n) = 0;
    virtual bool whole() = 0;                // the file's check number was right
private:
    bool stop(const char* why) { wrong = why; return false; }
    bool give(const uint8_t* p, size_t n) { if (n > size - out) return stop("a file is too long"); out += uint32_t(n); crc = uint32_t(crc32(crc, p, uInt(n))); return !take || data(p, n) || stop("a file could not be written"); }
    bool end();
    std::vector<uint8_t> head; uint32_t left = 0, size = 0, out = 0, crc = 0, sum = 0, method = 0; bool in = false, take = false, zlib = false, over = false; z_stream z;
};
