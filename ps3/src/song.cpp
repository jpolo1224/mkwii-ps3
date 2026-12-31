#include "song.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
namespace {
uint32_t w(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
int h(const uint8_t* p) { return int16_t(p[0] << 8 | p[1]); }
}
bool Song::open(const char* path) {
    f = std::fopen(path, "rb"); if (!f) return false;
    uint8_t d[4096] = {}; const size_t n = std::fread(d, 1, sizeof d, f); if (n < 256 || std::memcmp(d, "RSTM", 4)) return false;
    const uint32_t b = w(d + 16) + 8; if (b > n - 64) return false;
    const auto in_ = [&](uint32_t o, uint32_t k) { return o < n && k <= n - o; };
    const uint32_t i = b + w(d + b + 4), s = b + w(d + b + 20); if (!in_(i, 48) || !in_(s, 20) || d[i] != 2) return false;
    loops = d[i + 1]; sides = d[i + 2]; rate = uint32_t(d[i + 4]) << 8 | d[i + 5]; start = w(d + i + 8); data = w(d + i + 16); blocks = w(d + i + 20);
    size = w(d + i + 24); each = w(d + i + 28); lastSize = w(d + i + 32); last = w(d + i + 36); lastRoom = w(d + i + 40);
    if (!sides || sides > 2 || rate < 8000 || rate > 48000 || !blocks || each != uint32_t(PIECE) || size != each / 14 * 8 || last > each || lastSize > size || lastSize < (last + 13) / 14 * 8 - 7 || lastRoom > size || (loops && start % each)) return false;
    for (uint32_t k = 0; k < sides; k++) {
        const uint32_t c = b + w(d + s + 8 + k * 8); if (!in_(c, 8)) return false;
        const uint32_t a = b + w(d + c + 4); if (!in_(a, 46)) return false;
        for (int j = 0; j < 16; j++) side[k].c[j] = int16_t(h(d + a + uint32_t(j) * 2));
        side[k].y1 = h(d + a + 36); side[k].y2 = h(d + a + 38); side[k].l1 = h(d + a + 42); side[k].l2 = h(d + a + 44);
    }
    in.assign(size + 8, 0); return true;
}
int Song::next(int16_t* out) {
    if (!f) return 0;
    if (at >= blocks) { if (!loops || start / each >= blocks) return 0; at = start / each; }
    const bool end = at + 1 == blocks; const uint32_t n = end ? last : each, room = end ? lastRoom : size;
    for (uint32_t k = 0; k < sides; k++) {
        Side& s = side[k]; if (loops && at == start / each) {  // where the rounds start: as it was the first time, for some files have it wrong
            if (again) { s.y1 = s.l1; s.y2 = s.l2; } else { off = std::max({off, std::abs(s.y1 - s.l1), std::abs(s.y2 - s.l2)}); s.l1 = s.y1; s.l2 = s.y2; } }
        if (std::fseek(f, long(data + at * size * sides + k * room), SEEK_SET) || std::fread(in.data(), 1, end ? lastSize : size, f) != (end ? lastSize : size)) return 0;
        int y1 = s.y1, y2 = s.y2; const uint8_t* p = in.data(); int16_t* o = out + (sides == 2 ? 1 - k : 0);
        for (uint32_t i = 0; i < n; p += 8) {
            const int c1 = s.c[(p[0] >> 4 & 7) * 2], c2 = s.c[(p[0] >> 4 & 7) * 2 + 1], by = p[0] & 15;
            for (int j = 0; j < 14 && i < n; j++, i++, o += 2) {
                int x = p[1 + j / 2]; x = j & 1 ? x & 15 : x >> 4; if (x > 7) x -= 16;
                x = ((x * (1 << by) * 2048) + 1024 + c1 * y1 + c2 * y2) >> 11; x = std::min(32767, std::max(-32768, x)); y2 = y1; y1 = x; *o = int16_t(x); if (sides == 1) o[1] = int16_t(x);
            }
        }
        s.y1 = y1; s.y2 = y2;
    }
    if (loops && at == start / each) again = true;
    at++; return int(n);
}
#ifdef __PPU__
#include "ps3_runtime.h"
#include <atomic>
#include <pthread.h>
#include <string>
#include <unistd.h>
uint32_t sound_waiting();
namespace {
std::atomic<bool> s_stop{false}, s_other{false}; pthread_t s_thread; pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER; bool s_runs; std::string s_path;
void one(const std::string& path) {
    Song song; if (!song.open(path.c_str())) { ps3_log("[song] none\n"); return; }
    std::vector<int16_t> all(Song::PIECE * 2); sound_start(song.rate); float gain = 0; constexpr int STEP = 160;
    for (int n; (n = song.next(all.data())) > 0;) for (int i = 0; i < n; i += STEP) {
        while (sound_waiting() > 4000) usleep(4000);
        const int m = std::min(STEP, n - i); int16_t* p = all.data() + i * 2;
        for (int k = 0; k < m * 2; k++) p[k] = int16_t(float(p[k]) * gain);
        sound_push(reinterpret_cast<const uint8_t*>(p), uint32_t(m) * 4);
        if (s_stop || s_other) { if ((gain -= .012f) <= 0) return; } else gain = std::min(.6f, gain + .004f);
    }
}
void quiet() { for (int i = 0; i < 80 && sound_waiting() > 1; i++) usleep(5000); }
void* play(void*) {
    while (!s_stop) {
        s_other = false; pthread_mutex_lock(&s_lock); const std::string path = s_path; pthread_mutex_unlock(&s_lock);
        one(path); quiet(); while (!s_stop && !s_other) usleep(10000);  // the next one, at its own rate
    }
    return nullptr;
}
}
void song_start(const char* path) {
    pthread_mutex_lock(&s_lock); s_path = path; pthread_mutex_unlock(&s_lock); if (s_runs) { s_other = true; return; }
    s_stop = false; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 64 << 10); s_runs = !pthread_create(&s_thread, &a, play, nullptr);
}
void song_stop() { if (!s_runs) return; s_stop = true; pthread_join(s_thread, nullptr); s_runs = false; }
#endif
