#pragma once
// A song out of the player's own files, for the start menu: a stream of ADPCM (BRSTM), read piece by piece and played round and round.
#include <cstdint>
#include <cstdio>
#include <vector>
class Song {
public:
    ~Song() { if (f) std::fclose(f); }
    bool open(const char* path);
    int next(int16_t* rightLeft);  // the next piece, at most PIECE frames; how many there are, 0: no more to be had
    static constexpr int PIECE = 14336; uint32_t rate = 0;
private:
    struct Side { int16_t c[16]; int y1, y2, l1, l2; } side[2];
    std::FILE* f = nullptr; std::vector<uint8_t> in; bool loops = false, again = false;
    uint32_t sides = 0, start = 0, data = 0, blocks = 0, size = 0, each = 0, lastSize = 0, last = 0, lastRoom = 0, at = 0;
public:
    int off = 0;  // how far the start of the rounds is from what the file says it is (for the test: 0 for most)
};
void song_start(const char* path);  // on a thread of its own; instead of the one before; without such a file it stays quiet
void song_stop();                   // fades out, and comes back when it is quiet
