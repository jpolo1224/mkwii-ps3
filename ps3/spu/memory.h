// How the sound program reaches the game's memory from its SPU: everything goes over in transfers. What is written goes out in
// order and is there before anything read or said later (the b in getb and putb).
#pragma once
#include <spu_intrinsics.h>
#include <spu_mfcio.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
namespace std { using ::memcpy; using ::memset; using ::memcmp; }
enum { TAG = 1 };
constexpr uint32_t RAM_END = 0x82800000u, MOST = 1024;     // as in ps3_runtime.h; samples looked at in one go
inline uint32_t cached(uint32_t a) { return a ? (a & 0x1FFFFFFFu) | 0x80000000u : 0; }
inline bool inRam(uint32_t a, uint32_t n) { return (a >= 0x80000000u && a < RAM_END && n <= RAM_END - a) || (a >= 0x90000000u && a < 0x94000000u && n <= 0x94000000u - a); }
inline void arrived() { mfc_write_tag_mask(1u << TAG); mfc_read_tag_status_all(); }
static uint8_t s_window[8192 + 128] __attribute__((aligned(128))), s_going[4096] __attribute__((aligned(128))), s_heard[4096] __attribute__((aligned(128))); static uint32_t s_goingAt, s_heardAt = 1;
// good until the next call
inline const uint8_t* look(uint32_t a, uint32_t n) {
    a = cached(a); const uint32_t skew = a & 127, all = (skew + n + 127) & ~127u; if (!a || !inRam(a, n) || all > sizeof s_window) return nullptr;
    if (all) { mfc_getb(s_window, a - skew, all, TAG, 0, 0); arrived(); }
    return s_window + skew;
}
inline void put(uint32_t a, const void* from, uint32_t n) {
    a = cached(a); if (!a || !inRam(a, n) || n > 2048) return;
    if (s_goingAt + n + 16 > sizeof s_going) { arrived(); s_goingAt = 0; }
    uint8_t* p = s_going + s_goingAt + (a & 15); s_goingAt = (s_goingAt + (a & 15) + n + 15) & ~15u; memcpy(p, from, n);
    while (n) {     // whole sixteens, and what is before and behind them in 1, 2, 4 or 8 bytes
        uint32_t k = n & ~15u; if (a & 15 || !k) for (k = 8; a & (k - 1) || k > n; k >>= 1) {}
        mfc_put(p, a, k, TAG, 0, 0); p += k; a += k; n -= k;
    }
}
// A sound's samples, which are read from front to back: 2 KB of them stay here. n: at most 2048
inline const uint8_t* samples(uint32_t a, uint32_t n) {
    if (!inRam(a, n)) return nullptr;
    if (s_heardAt & 1 || a < s_heardAt || a + n > s_heardAt + sizeof s_heard) {
        s_heardAt = a & ~127u; uint32_t all = sizeof s_heard; const uint32_t end = s_heardAt < 0x90000000u ? RAM_END : 0x94000000u; if (all > end - s_heardAt) all = end - s_heardAt;
        mfc_getb(s_heard, s_heardAt, all, TAG, 0, 0); arrived();
    }
    return s_heard + (a - s_heardAt);
}
inline void forget() { s_heardAt = 1; }
// Something of the game's that is used and changed here, and goes back at the end
template <class T> struct Held {
    uint32_t at; T here __attribute__((aligned(16))); T& v = here;
    explicit Held(uint32_t a) : at(a) { memcpy(&here, look(a, sizeof(T)), sizeof(T)); } ~Held() { put(at, &here, sizeof(T)); }
};
