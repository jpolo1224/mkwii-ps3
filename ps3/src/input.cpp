// Up to four PS3 controllers as GameCube controllers, which the game knows by itself: it reads them all through one function,
// PADRead. The Wii Remote's library is told that there is no remote; what the game calls of its driver is ours, which is
// never started.
#include "menu.h"
#include "online.h"
#include "ps3_runtime.h"
#include "seats.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <io/pad.h>

namespace {
enum : uint16_t { LEFT = 1, RIGHT = 2, DOWN = 4, UP = 8, Z = 0x10, R = 0x20, L = 0x40, A = 0x100, B = 0x200, X = 0x400, Y = 0x800, START = 0x1000 };
struct Step { int fields = 0; char buttons[16] = {}; int lx = 0, ly = 0, rx = 0, ry = 0; };
struct Player : Seat {
    bool was = false, motor = false, shaking = false, driven = false; int had = -1; padData pad = {};
    Step steps[256] = {}; int stepCount = 0, step = 0, stepDone = 0, wait = 0;
};
Player s_players[4]; bool s_taken, s_some;  // some: there is a controller, whether somebody plays with it or not
struct Port { bool on = false; padData now = {}; } s_ports[7];

bool does(const padData& p, int act) {  // is one of the buttons held that do this?
    const auto is = [&](unsigned on, int button) { return on && set[button] == act; };
    return is(p.BTN_CROSS, S_CROSS) || is(p.BTN_CIRCLE, S_CIRCLE) || is(p.BTN_SQUARE, S_SQUARE) || is(p.BTN_TRIANGLE, S_TRIANGLE) || is(p.BTN_L1, S_L1) || is(p.BTN_R1, S_R1) || is(p.BTN_L2, S_L2) || is(p.BTN_R2, S_R2);
}
// Moving with the D-pad: it pushes the left stick all the way, or half way while a button is held that is set to Walk, and the
// stick is nothing (it may be broken) or the D-pad
void directions(padData& p) {
    if (!set[S_MOVE] || p.len <= 0) return;
    const int x = int(p.ANA_L_H & 255) - 128, y = int(p.ANA_L_V & 255) - 128, right = !!p.BTN_RIGHT - !!p.BTN_LEFT, down = !!p.BTN_DOWN - !!p.BTN_UP;
    const int far = (right && down ? 90 : 127) * (does(p, ACT_WALK) ? 55 : 100) / 100;
    p.ANA_L_H = unsigned(128 + right * far); p.ANA_L_V = unsigned(127 + down * far); const bool swapped = set[S_MOVE] == 2;
    p.BTN_LEFT = swapped && x < -70; p.BTN_RIGHT = swapped && x > 70; p.BTN_UP = swapped && y < -70; p.BTN_DOWN = swapped && y > 70;
}
uint16_t buttons(const padData& p) {
    uint16_t b = 0; if (p.len <= 0) return 0;
    if (does(p, ACT_A)) b |= A; if (does(p, ACT_B)) b |= B; if (does(p, ACT_X)) b |= X; if (does(p, ACT_Y)) b |= Y;
    if (does(p, ACT_Z)) b |= Z; if (does(p, ACT_L)) b |= L; if (does(p, ACT_R)) b |= R; if (p.BTN_START) b |= START;
    if (p.BTN_UP) b |= UP; if (p.BTN_DOWN) b |= DOWN; if (p.BTN_LEFT) b |= LEFT; if (p.BTN_RIGHT) b |= RIGHT;
    return b;
}
// A round stick with a dead middle, as far as a GameCube controller's goes: about 100 to each side
void stick(const padData& pad, unsigned x, unsigned y, int8_t* out) {
    const float a = (int(x & 255) - 128) / 127.0f, b = (127 - int(y & 255)) / 127.0f, l = sqrtf(a * a + b * b); out[0] = out[1] = 0;
    const float dead = set[S_DEAD] / 100.0f; if (pad.len <= 0 || l < dead || l <= 0.0f) return;
    const float k = std::min((l - dead) / (0.92f - dead), 1.0f) * 100.0f / l; out[0] = int8_t(lrintf(a * k)); out[1] = int8_t(lrintf(b * k));
}
// debug/drive.txt: the first controller drives by itself, for tests nobody plays: in a race along the way the computer's karts take
// (the track's own points), everywhere else the button that goes on is pressed now and then.
uint32_t peek(uint32_t a) { return a - 0x80000000u < 0x1800000u || a - 0x90000000u < 0x4000000u ? *reinterpret_cast<const uint32_t*>(ram(a)) : 0; }
float number(uint32_t a) { const uint32_t v = peek(a); float f; std::memcpy(&f, &v, 4); return f; }
// debug/tour.txt: the tracks to go to one after another, whatever is chosen, as the game's numbers for them in hex, and one lap each
// ff: whatever the game itself comes to, with other cups and drivers chosen in the menus.
// (when a race's scene begins again the game takes the number chosen in the menu once more, while the track that is loaded stays: on 1f,
// whose ship wants a list made for that number only, the game then falls over. No fault of ours: chosen in the menu it runs. Test 1f that way.)
bool s_any, s_battle;     // (fb: the same with battles)
void tour(bool racing) {
    static int many = -1, at; static uint8_t list[64]; static bool was;
    if (many < 0) { many = 0; if (FILE* f = std::fopen("/dev_hdd0/game/" PS3_ID "/USRDIR/debug/tour.txt", "r")) { unsigned v; while (many < 64 && std::fscanf(f, "%x", &v) == 1) list[many++] = uint8_t(v); std::fclose(f); } s_any = many && list[0] >= 0xFB; s_battle = s_any && list[0] == 0xFB; }
    if (!many) return;
    // (the game begins a race's scene twice after another race: what lasted less than ten seconds was not one)
    static unsigned lasted; if (racing) lasted++;
    if (was && !racing && lasted > 600) { lasted = 0; if (++at == many) { at = 0; ps3_log("[pad] the tour is over\n"); } }
    if (!was && racing && lasted < 2) ps3_log("[pad] track %x, %d of %d\n", list[at], at + 1, many); was = racing;
    const uint32_t c = peek(0x809B8F68u); if (!c) return;
    // (the race's number stays low: a cup that ends goes on to a place of its own)
    if (!s_any) for (uint32_t o : {0u, 0xBF0u}) { *reinterpret_cast<uint32_t*>(ram(c + o + 0xB68)) = list[at]; uint8_t& n = *reinterpret_cast<uint8_t*>(ram(c + o + 0xB8C)); if (n > 1) n = 1; }
    // the first lap is the last one for all: RaceinfoPlayer's own two counts of laps (8052fe70)
    if (racing && !s_battle) if (const uint32_t all = peek(peek(0x809B8F70u) + 12)) for (unsigned i = 0; i < 12; i++) if (const uint32_t one = peek(all + 4 * i)) if (peek(one + 36) >> 8 == 0x101) { const uint8_t laps = *reinterpret_cast<uint8_t*>(ram(c + 0xB8D)), last = laps && laps < 10 ? laps : 3; *reinterpret_cast<uint16_t*>(ram(one + 36)) = last; *reinterpret_cast<uint8_t*>(ram(one + 38)) = last; }
}
bool drives(padData& pad, int n) {   // (the others by themselves only in races: into one they come by their files)
    static struct { unsigned t, group, point, still, back, races; uint32_t track; float was[3]; } all[4]; auto& [t, group, point, still, back, races, track, was] = all[n]; static int asks = -1;
    struct stat st; if (asks < 0) { asks = !stat("/dev_hdd0/game/" PS3_ID "/USRDIR/debug/drive.txt", &st); if (asks && st.st_size && st.st_size < 3) if (FILE* f = std::fopen("/dev_hdd0/game/" PS3_ID "/USRDIR/debug/drive.txt", "r")) { if (std::fgetc(f) == 'r') asks = 2; std::fclose(f); } if (asks) ps3_log("[pad] drives by itself\n"); }  // r: in races only, the menus are somebody's
    if (!asks || (n && asks != 2)) return false;
    t++;
    const uint32_t file = peek(peek(peek(0x809B8F28u) + 4)), mine = peek(0x809B8F68u) ? peek(peek(0x809B8F68u) + 0xB84) >> (24 - 8 * n) & 255 : 0, body = peek(peek(peek(peek(peek(peek(0x809BD110u) + 32) + 4 * (mine < 12 ? mine : 0))) + 8) + 144), kart = body ? peek(body + 4) : 0;
    const bool racing = file && kart && peek(file) == 0x524B4D44u && (!n || mine < 12); if (!n) tour(racing);
    if (asks == 2 && !racing) return false;
    std::memset(&pad, 0, sizeof pad); pad.len = 24; pad.ANA_L_H = pad.ANA_L_V = pad.ANA_R_H = pad.ANA_R_V = 128;
    // the page in front, by the game's list of them: on the one with the cups the next cup is chosen (6e), and at the row's end the next page
    const uint32_t section = peek(peek(0x809BD508u)), pages = peek(section + 0x37C), page = section && pages - 1 < 11 ? peek(peek(section + 0x354 + 4 * (pages - 1)) + 4) : 0; const bool cups = page == 0x6E || page == 0x78;
    if (s_any && !racing && !n) { static uint32_t shown; static unsigned told; if (page != shown && told++ < 80) ps3_log("[pad] page %x of section %x\n", unsigned(page), unsigned(peek(section))); shown = page; }
    if (!racing) {
        track = 0; static unsigned here; here = cups && !n ? here + 1 : 0;
        if (cups && s_any && races) {   // the next cup; after the last of a row the arrow, and on the page that comes the row's first
            const unsigned k = here % 200; pad.BTN_RIGHT = here < 200 && k >= 60 && k < 66; pad.BTN_LEFT = here >= 200 && ((k >= 60 && k < 66) || (k >= 85 && k < 91) || (k >= 110 && k < 116)); pad.BTN_CROSS = k >= 160 && k < 166; return true;
        }
        static unsigned one; one = page == 0x69 ? one + 1 : 0;
        if (s_battle && one && one < 330) { pad.BTN_DOWN = one >= 60 && one < 240 && one % 60 < 6; pad.BTN_CROSS = one >= 300 && one < 306; return true; }   // the battles are the fourth of the page's four
        pad.BTN_CROSS = t % 90 < 6; pad.BTN_RIGHT = s_any && !cups && t / 90 % 3 == 0 && t < 5400 && t % 90 >= 40 && t % 90 < 46; return true;
    }
    const uint32_t head = peek(file + 8) & 0xFFFF; uint32_t points = 0, ways = 0;
    for (unsigned i = 0; i < 15; i++) { const uint32_t q = file + head + peek(file + 16 + 4 * i); if (peek(q) == 0x454E5054u) points = q; if (peek(q) == 0x454E5048u) ways = q; }
    const unsigned many = peek(points + 4) >> 16, groups = peek(ways + 4) >> 16; if (!many || !groups) { pad.BTN_CROSS = t % 90 < 6; return true; }
    const float me[3] = {number(kart + 104), number(kart + 108), number(kart + 112)}, qx = number(kart + 240), qy = number(kart + 244), qz = number(kart + 248), qw = number(kart + 252);
    const float fx = 2 * (qx * qz + qw * qy), fz = 1 - 2 * (qx * qx + qy * qy);
    const auto where = [&](unsigned p, float* v) { for (int i = 0; i < 3; i++) v[i] = number(points + 8 + 20 * p + 4 * i); };
    const auto way = [&](unsigned g, unsigned byte) { return peek(ways + 8 + 16 * g + (byte & ~3u)) >> (24 - 8 * (byte & 3)) & 255; };
    const auto next = [&](unsigned& g, unsigned& p) { if (++p < way(g, 0) + way(g, 1)) return; unsigned to = way(g, 8 + (races + t / 600) % 2); if (to >= groups) to = way(g, 8); if (to >= groups) to = 0; g = to; p = way(g, 0); };
    const float moved = fabsf(me[0] - was[0]) + fabsf(me[1] - was[1]) + fabsf(me[2] - was[2]); std::memcpy(was, me, sizeof was);
    if (track != file || moved > 1500) {   // begin with the nearest one, and so after being put back on the track
        if (track != file) { races++; ps3_log("[pad] player %d drives a track with %u points in %u ways\n", n + 1, many, groups); } track = file; float best = 1e30f;
        for (unsigned g = 0; g < groups; g++) for (unsigned p = way(g, 0); p < way(g, 0) + way(g, 1); p++) { float v[3]; where(p, v); const float x = v[0] - me[0], y = v[1] - me[1], z = v[2] - me[2], d = x * x + 4 * y * y + z * z; if (d < best) best = d, group = g, point = p; }
        next(group, point);
    }
    float v[3]; where(point, v); float x = v[0] - me[0], z = v[2] - me[2], far = sqrtf(x * x + z * z);
    if (far < 900 || (far < 2500 && x * fx + z * fz < 0)) { next(group, point); where(point, v); x = v[0] - me[0]; z = v[2] - me[2]; far = sqrtf(x * x + z * z); }
    if (s_any && !n) {   // on a tour no track may keep it: stuck for eight seconds, or once it drove for 45, it is put down at the next point
        static unsigned on, stay, last; if (races != last) { last = races; on = stay = 0; } static unsigned held; if (held != point) { held = point; stay = 0; }
        if (++on == 45 * 60) ps3_log("[pad] goes on in steps\n");
        if (on % (60 * 60) == 0) if (const uint32_t all = peek(peek(0x809B8F70u) + 12)) { char l[64]; int m = 0; for (unsigned i = 0; i < 12; i++) m += snprintf(l + m, sizeof l - m, " %x", unsigned(peek(peek(all + 4 * i) + 36) >> 16)); ps3_log("[pad] laps:%s\n", l); }
        const auto put = [&](const float* to) { for (int i = 0; i < 3; i++) { const float w = to[i] + (i == 1 ? 120.f : 0.f); std::memcpy(ram(kart + 104 + 4 * i), &w, 4); was[i] = w; } stay = 0; };
        if (s_battle || on <= 45 * 60) { if (++stay > 480 && on > 600) put(v); }
        else if (++stay > (on > 80 * 60 ? 30u : 12u)) {   // through the track's checkpoints, group after group: whatever the ways, that is a lap
            static unsigned g, c; uint32_t checks = 0, order = 0, again = 0;
            for (unsigned i = 0; i < 15; i++) { const uint32_t q = file + head + peek(file + 16 + 4 * i); if (peek(q) == 0x434B5054u) checks = q; if (peek(q) == 0x434B5048u) order = q; if (peek(q) == 0x4A475054u) again = q; }
            const auto mid = [&](unsigned k, float* m) { const uint32_t a = checks + 8 + 20 * k; m[0] = (number(a) + number(a + 8)) / 2; m[1] = (number(a + 4) + number(a + 12)) / 2; };
            const auto part = [&](unsigned k, unsigned byte) { return peek(order + 8 + 16 * k + (byte & ~3u)) >> (24 - 8 * (byte & 3)) & 255; };
            const unsigned all_c = checks ? peek(checks + 4) >> 16 : 0, all_g = order ? peek(order + 4) >> 16 : 0;
            if (all_c && all_g) {
                static unsigned begun; if (begun != races || moved > 1500) { begun = races;   // (moved: the game has put it back)
                    float best = 1e30f; for (unsigned a = 0; a < all_g; a++) for (unsigned k = part(a, 0); k < part(a, 0) + part(a, 1); k++) { float m[2]; mid(k, m); const float x1 = m[0] - me[0], z1 = m[1] - me[2]; if (x1 * x1 + z1 * z1 < best) { best = x1 * x1 + z1 * z1; g = a; c = k; } } }
                float a[2], b[2]; mid(c, a); const unsigned spot = peek(checks + 8 + 20 * c + 16) >> 24; if (++c >= part(g, 0) + part(g, 1)) { unsigned to = part(g, 8); if (to >= all_g) to = 0; g = to; c = part(g, 0); } mid(c, b);
                float to[3] = {(a[0] + b[0]) / 2, 0, (a[1] + b[1]) / 2}, best = 1e30f;
                for (unsigned k = 0; k < many; k++) { float e[3]; where(k, e); const float x1 = e[0] - to[0], z1 = e[2] - to[2]; const float y1 = (e[1] - me[1]) * .7f, d = x1 * x1 + z1 * z1 + y1 * y1; if (d < best) best = d, to[1] = e[1]; }   // of roads above each other the one it is on
                // on later rounds the height is that of the place the game itself puts karts back to from here
                if (on > 80 * 60 && again && spot < peek(again + 4) >> 16) to[1] = number(again + 8 + 28 * spot + 4) + 60.f;
                put(to);
            }
        }
    }
    const float right = (-x * fz + z * fx) / (far + 1), ahead = (x * fx + z * fz) / (far + 1); float turn = ahead < 0 ? (right > 0 ? 1.f : -1.f) : right * 2.6f; if (turn > 1) turn = 1; if (turn < -1) turn = -1;
    still = moved < 1.5f ? still + 1 : 0; if (still > 240) { back = 70; still = 0; }
    if (back) { back--; pad.BTN_CIRCLE = 1; turn = -turn; } else pad.BTN_CROSS = t % 600 > 3;   // let go now and then: menus want a new press
    pad.ANA_L_H = unsigned(128 + int(turn * 120)); if (t % 400 < 8) pad.BTN_L1 = 1;
    return true;
}
// debug/pad1.txt to pad4.txt: what is pressed, for tests nobody plays: lines of "refreshes buttons leftX leftY rightX rightY",
// the buttons letters (X O S T cross, circle, square, triangle, L R 1, l2 and r2 as 2 and 3, + start, ^ v < > the cross of
// directions, or . for none), the sticks -100 to 100 with up positive. The file is removed when read.
bool played(int n) {
    Player& s = s_players[n]; static int asks = -1; struct stat st;
    if (asks < 0) asks = !stat("/dev_hdd0/game/" PS3_ID "/USRDIR/debug", &st);
    if (!asks) return false;
    if ((s.driven = drives(s.pad, n))) return true;
    if (s.step >= s.stepCount) {
        if (++s.wait < 15) return false;
        char file[80]; snprintf(file, sizeof file, "/dev_hdd0/game/" PS3_ID "/USRDIR/debug/pad%d.txt", n + 1);
        s.wait = 0; FILE* f = std::fopen(file, "r"); if (!f) return false;
        s.stepCount = s.step = s.stepDone = 0; Step p;
        while (s.stepCount < 256 && std::fscanf(f, "%d %15s %d %d %d %d", &p.fields, p.buttons, &p.lx, &p.ly, &p.rx, &p.ry) == 6) s.steps[s.stepCount++] = p;
        std::fclose(f); std::remove(file); ps3_log("[pad] %d steps to play\n", s.stepCount); if (!s.stepCount) return false;
    }
    const Step& p = s.steps[s.step]; std::memset(&s.pad, 0, sizeof s.pad); s.pad.len = 24; const auto has = [&](char c) { return std::strchr(p.buttons, c) != nullptr; };
    s.pad.BTN_CROSS = has('X'); s.pad.BTN_CIRCLE = has('O'); s.pad.BTN_SQUARE = has('S'); s.pad.BTN_TRIANGLE = has('T'); s.pad.BTN_L1 = has('L'); s.pad.BTN_R1 = has('R'); s.pad.BTN_L2 = has('2'); s.pad.BTN_R2 = has('3');
    s.pad.BTN_START = has('+'); s.pad.BTN_SELECT = has('M'); s.pad.BTN_UP = has('^'); s.pad.BTN_DOWN = has('v'); s.pad.BTN_LEFT = has('<'); s.pad.BTN_RIGHT = has('>');
    s.pad.ANA_L_H = unsigned(128 + p.lx * 127 / 100); s.pad.ANA_L_V = unsigned(127 - p.ly * 127 / 100); s.pad.ANA_R_H = unsigned(128 + p.rx * 127 / 100); s.pad.ANA_R_V = unsigned(127 - p.ry * 127 / 100);
    if (++s.stepDone >= p.fields) { s.step++; s.stepDone = 0; if (s.step == s.stepCount) ps3_log("[pad] played\n"); }
    return true;
}
void nothing(padData& p) { const auto len = p.len; std::memset(&p, 0, sizeof p); p.len = len; p.ANA_L_H = p.ANA_L_V = p.ANA_R_H = p.ANA_R_V = 128; }
// Select and Start together open the settings: anyone's, but the game hears of nobody while they are open
void settingsMenu() {
    static bool swallow; unsigned m = 0; bool ends = false;
    for (const Player& s : s_players) {
        const padData& p = s.pad; if (p.len <= 0) continue;
        if (p.BTN_SELECT && p.BTN_START) m |= M_OPEN;
        const int x = int(p.ANA_L_H & 255) - 128, y = int(p.ANA_L_V & 255) - 128; ends |= p.BTN_START || p.BTN_SELECT;
        if (p.BTN_UP || y < -70) m |= M_UP; if (p.BTN_DOWN || y > 70) m |= M_DOWN; if (p.BTN_LEFT || x < -70) m |= M_LEFT; if (p.BTN_RIGHT || x > 70) m |= M_RIGHT;
        if (p.BTN_CROSS) m |= M_OK; if (p.BTN_CIRCLE) m |= M_BACK; if (p.BTN_L1) m |= M_PREV; if (p.BTN_R1) m |= M_NEXT; if (p.BTN_TRIANGLE) m |= M_MORE;
    }
    const bool was = menu_open; menu_input(m);
    if (menu_open || was || menu_asking) swallow = true; else if (!m && !ends) swallow = false;  // what closed it is not the game's
    if (swallow) for (Player& s : s_players) nothing(s.pad);
}
}
// Once for every refresh
void input_field() {
    static bool begun; if (!begun) { begun = true; ps3_log("[pad] controllers: %x\n", unsigned(ioPadInit(7))); }
    static padInfo info; if (ioPadGetInfo(&info)) return;
    s_taken = info.info & 1; s_some = false; bool on[7], pressed[7];
    for (int i = 0; i < 7; i++) {
        static padData now; Port& p = s_ports[i]; on[i] = info.status[i] & 1; s_some |= on[i];
        if (on[i] != p.on) { p.on = on[i]; std::memset(&p.now, 0, sizeof p.now); ps3_log("[pad] controller %d %s\n", i + 1, on[i] ? "here" : "gone"); }
        if (on[i] && ioPadGetData(i, &now) == 0 && now.len > 0) p.now = now;  // nothing new: as it was
        pressed[i] = !s_taken && p.now.len > 0 && ((p.now.button[2] | p.now.button[3]) & 255);
    }
    seat_players(s_players, 4, on, pressed, 7);
    for (int n = 0; n < 4; n++) {
        Player& s = s_players[n];
        if (s.here != s.was || s.port != s.had) {
            if (s.was && s.had >= 0 && s.shaking && on[s.had]) { padActParam a; std::memset(&a, 0, sizeof a); ioPadSetActDirect(s.had, &a); }
            s.was = s.here; s.had = s.port; s.shaking = false; ps3_log("[pad] player %d: controller %d %s\n", n + 1, s.port + 1, s.here ? "here" : "gone");
        }
        if (played(n)) { directions(s.pad); continue; }
        if (s.here) s.pad = s_ports[s.port].now; else { std::memset(&s.pad, 0, sizeof s.pad); s.pad.len = 0; }
        if (s_taken) nothing(s.pad); directions(s.pad);
    }
    settingsMenu();
    for (Player& s : s_players) if (s.here && s.shaking != (s.motor && !s_taken && !menu_open && set[S_RUMBLE])) {
        s.shaking = !s.shaking; padActParam a; std::memset(&a, 0, sizeof a); a.small_motor = s.shaking; a.large_motor = s.shaking ? 160 * set[S_RUMBLE_SIZE] / 100 : 0; ioPadSetActDirect(s.port, &a);
    }
}
#define GIVE(v) { c.gpr[3] = uint32_t(v); return false; }

// ---- the GameCube controllers' library
GAME_FUNCTION(0x801B3A2C, SISetSamplingRate) { (void)c; return false; }
GAME_FUNCTION(0x801AF03C, PADReset) GIVE(1)
GAME_FUNCTION(0x801AF144, PADRecalibrate) GIVE(1)
GAME_FUNCTION(0x801AF250, PADInit) GIVE(1)
// (four records of 12 bytes): which of them can shake
void online_local_pad(int i, uint8_t* r) {
    const Player& s = s_players[i & 3]; std::memset(r, 0, 12); if (!s.here && !s.driven && s.step >= s.stepCount) { if (i || s.port >= 0 || !s_some) r[10] = 0xFF; return; }  // none there (the first player is, before anyone has pressed a button: the game waits for one)
    const padData& p = s.pad; const uint16_t b = buttons(p); r[0] = uint8_t(b >> 8); r[1] = uint8_t(b);
    stick(p, p.ANA_L_H, p.ANA_L_V, reinterpret_cast<int8_t*>(r + 2)); stick(p, p.ANA_R_H, p.ANA_R_V, reinterpret_cast<int8_t*>(r + 4));
    r[6] = b & L ? 255 : 0; r[7] = b & R ? 255 : 0; r[8] = b & A ? 255 : 0; r[9] = b & B ? 255 : 0;
}
// The page about the Wii Remote's strap (StrapScene::draw) stays black, and whoever is the first with a controller goes on from it
static uint32_t s_strap;
GAME_FUNCTION(0x80007BC8, strap_draw) { (void)c; s_strap = 3; return false; }
GAME_FUNCTION(0x801AF3AC, PADRead) {
    uint32_t can = 0; bool goes = s_strap != 0; if (goes) s_strap--;
    for (uint32_t i = 0; i < 4; i++) {
        uint8_t* const r = ram(c.gpr[3] + 12 * i); online_local_pad(int(i), r); if (online_on()) online_pad(int(i), r);
        if (goes && r[10] != 0xFF) { r[0] |= A >> 8; r[1] |= A & 255; goes = false; }
        if (r[10] != 0xFF) can |= 0x80000000u >> i;
    }
    GIVE(can)
}
GAME_FUNCTION(0x801AF868, PADControlMotor) {
    const int n = c.gpr[3] < 4 ? online_on() ? online_motor(int(c.gpr[3])) : int(c.gpr[3]) : -1; if (n >= 0 && n < 4) s_players[n].motor = c.gpr[4] == 1;
    return false;
}

// ---- the remotes' library: there is none
constexpr int NO_REMOTE = -1; constexpr uint32_t NOTHING = 253;
static bool refused(uint32_t function, uint32_t channel) { if (function) kernel_call(function, channel, uint32_t(NO_REMOTE)); return true; }
GAME_FUNCTION(0x801972E0, KPADRead) GIVE(0)
GAME_FUNCTION(0x801BF524, WPADInit) { (void)c; return false; }
GAME_FUNCTION(0x801BF594, WPADStartSimpleSync) GIVE(0)
GAME_FUNCTION(0x801BF59C, WPADStopSimpleSync) GIVE(0)
GAME_FUNCTION(0x801BF5A0, WPADCancelSync) GIVE(0)
GAME_FUNCTION(0x801BF5A4, WPADRegisterAllocator) { (void)c; return false; }
GAME_FUNCTION(0x801BF5A8, WPADGetWorkMemorySize) GIVE(0)
GAME_FUNCTION(0x801BF5AC, WPADGetLibraryStatus) GIVE(0)
GAME_FUNCTION(0x801BF5B0, WPADGetStatus) GIVE(0)
GAME_FUNCTION(0x801BF674, WPADGetSensorBarPosition) GIVE(1)
GAME_FUNCTION(0x801C0730, WPADGetAccGravityUnit) { if (c.gpr[5]) for (int i = 0; i < 3; i++) at<int16_t>(c.gpr[5] + 2 * i) = 100; return false; }
GAME_FUNCTION(0x801C082C, WPADDisconnect) { (void)c; return false; }
GAME_FUNCTION(0x801C08F0, WPADProbe) { if (c.gpr[4]) at(c.gpr[4]) = NOTHING; GIVE(NO_REMOTE) }
GAME_FUNCTION(0x801C097C, WPADSetSamplingCallback) GIVE(0)
GAME_FUNCTION(0x801C09E4, WPADSetConnectCallback) GIVE(0)
GAME_FUNCTION(0x801C0A4C, WPADSetExtensionCallback) GIVE(0)
GAME_FUNCTION(0x801C0AB4, WPADGetDataFormat) GIVE(0)
GAME_FUNCTION(0x801C0AFC, WPADSetDataFormat) GIVE(NO_REMOTE)
GAME_FUNCTION(0x801C0C04, WPADGetInfoAsync) { refused(c.gpr[5], c.gpr[3]); GIVE(NO_REMOTE) }
GAME_FUNCTION(0x801C0E24, WPADControlMotor) { (void)c; return false; }
GAME_FUNCTION(0x801C174C, WPADIsSpeakerEnabled) GIVE(0)
GAME_FUNCTION(0x801C1790, WPADControlSpeaker) { refused(c.gpr[5], c.gpr[3]); GIVE(NO_REMOTE) }
GAME_FUNCTION(0x801C2DAC, WPADGetSpeakerVolume) GIVE(0x59)
GAME_FUNCTION(0x801C2F68, WPADCanSendStreamData) GIVE(0)
GAME_FUNCTION(0x801C2FEC, WPADSendStreamData) GIVE(NO_REMOTE)
GAME_FUNCTION(0x801C31FC, WPADGetDpdSensitivity) GIVE(3)
GAME_FUNCTION(0x801C3204, WPADIsDpdEnabled) GIVE(0)
GAME_FUNCTION(0x801C3278, WPADControlDpd) { refused(c.gpr[5], c.gpr[3]); GIVE(NO_REMOTE) }
