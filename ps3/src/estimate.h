// The Wii's processor answers "about 1 / x" (fres) and "about 1 / root of x" (frsqrte) from a table with straight lines between, and a
// game played with others over a network needs the very same numbers. The two tables and how they are read are Dolphin's
// (Source/Core/Common/FloatUtils.cpp, Copyright 2018 Dolphin Emulator Project, GPL-2.0-or-later).
#pragma once
#include <cstdint>
#include <cstring>
struct EstimateLine { int32_t base, step; };
constexpr EstimateLine ESTIMATE_RES[32] = {
    {0x7ff800, 0x3e1}, {0x783800, 0x3a7}, {0x70ea00, 0x371}, {0x6a0800, 0x340}, {0x638800, 0x313}, {0x5d6200, 0x2ea}, {0x579000, 0x2c4}, {0x520800, 0x2a0},
    {0x4cc800, 0x27f}, {0x47ca00, 0x261}, {0x430800, 0x245}, {0x3e8000, 0x22a}, {0x3a2c00, 0x212}, {0x360800, 0x1fb}, {0x321400, 0x1e5}, {0x2e4a00, 0x1d1},
    {0x2aa800, 0x1be}, {0x272c00, 0x1ac}, {0x23d600, 0x19b}, {0x209e00, 0x18b}, {0x1d8800, 0x17c}, {0x1a9000, 0x16e}, {0x17ae00, 0x15b}, {0x14f800, 0x15b},
    {0x124400, 0x143}, {0x0fbe00, 0x143}, {0x0d3800, 0x12d}, {0x0ade00, 0x12d}, {0x088400, 0x11a}, {0x065000, 0x11a}, {0x041c00, 0x108}, {0x020c00, 0x106}};
constexpr EstimateLine ESTIMATE_ROOT[32] = {
    {0x1a7e800, 0x568}, {0x17cb800, 0x4f3}, {0x1552800, 0x48d}, {0x130c000, 0x435}, {0x10f2000, 0x3e7}, {0x0eff000, 0x3a2}, {0x0d2e000, 0x365}, {0x0b7c000, 0x32e},
    {0x09e5000, 0x2fc}, {0x0867000, 0x2d0}, {0x06ff000, 0x2a8}, {0x05ab800, 0x283}, {0x046a000, 0x261}, {0x0339800, 0x243}, {0x0218800, 0x226}, {0x0105800, 0x20b},
    {0x3ffa000, 0x7a4}, {0x3c29000, 0x700}, {0x38aa000, 0x670}, {0x3572000, 0x5f2}, {0x3279000, 0x584}, {0x2fb7000, 0x524}, {0x2d26000, 0x4cc}, {0x2ac0000, 0x47e},
    {0x2881000, 0x43a}, {0x2665000, 0x3fa}, {0x2468000, 0x3c2}, {0x2287000, 0x38e}, {0x20c1000, 0x35e}, {0x1f12000, 0x332}, {0x1d79000, 0x30a}, {0x1bf4000, 0x2e6}};
inline double estimate_res(double x) {
    uint64_t in; std::memcpy(&in, &x, 8); const uint64_t sign = in & 1ull << 63, part = in & 0xFFFFFFFFFFFFFull; const uint32_t e = uint32_t(in >> 52) & 0x7FF; uint64_t r;
    if (!e && !part) r = sign | 0x7FFull << 52; else if (e == 0x7FF) r = part ? in | 1ull << 51 : sign;
    else if (e < 895) r = sign | 0x47EFFFFFE0000000ull; else if (e >= 1149) r = sign;
    else { const uint32_t i = uint32_t(part >> 37); const EstimateLine& l = ESTIMATE_RES[i >> 10]; r = sign | uint64_t(0x7FD - e) << 52 | uint64_t(uint32_t(l.base - (l.step * int32_t(i & 1023) + 1) / 2)) << 29; }
    double out; std::memcpy(&out, &r, 8); return out;
}
inline double estimate_root(double x) {
    uint64_t in; std::memcpy(&in, &x, 8); uint64_t part = in & 0xFFFFFFFFFFFFFull; int32_t e = int32_t(in >> 52) & 0x7FF; const uint64_t sign = in & 1ull << 63; uint64_t r;
    if (!e && !part) r = sign | 0x7FFull << 52; else if (e == 0x7FF && part) r = in | 1ull << 51; else if (sign) r = 0x7FF8ull << 48; else if (e == 0x7FF) r = 0;
    else {
        if (!e) { do { e--; part <<= 1; } while (!(part >> 52)); part &= 0xFFFFFFFFFFFFFull; e++; }
        const uint32_t i = uint32_t((uint64_t(e & 1) << 52 | part) >> 37); const EstimateLine& l = ESTIMATE_ROOT[i >> 11];
        r = uint64_t((0x3FF - ((e - 0x3FD) >> 1)) & 0x7FF) << 52 | uint64_t(uint32_t(l.base - l.step * int32_t(i & 2047))) << 26;
    }
    double out; std::memcpy(&out, &r, 8); return out;
}
