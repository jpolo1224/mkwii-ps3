// The port's own settings and their menu, after the one of the author's 3D Land port. It lies over the finished picture and is
// drawn with the commands the game itself uses (as in nsmbw-ps3's overlay.cpp): the game's state is put back afterwards.
#include "menu.h"
#include "ps3_runtime.h"
#include "font.h"
#include "song.h"
#include "import.h"
#include "miis.h"
#include "../gx/src/video/rsx/pad_pictures.h"
#include <atomic>
#include <cstdio>
#include <pthread.h>
#include <cstring>
#include <cmath>
#include <initializer_list>
#include <vector>
#include <sys/process.h>
#include <string>
#include <time.h>
#include <sysutil/sysutil.h>
#include <sysutil/msg.h>
#include <unistd.h>

struct GxSink {  // ps3/gx/src/platform/ps3/renderer_glue.c
    void* ctx;
    void (*load_cp)(void*, uint8_t, uint32_t);
    void (*load_xf)(void*, uint16_t, const uint32_t*, unsigned);
    void (*load_bp)(void*, uint32_t);
    void (*load_index)(void*, uint8_t, uint16_t, uint16_t, uint8_t);
    void (*draw)(void*, uint8_t, unsigned, uint16_t, const uint8_t*, uint32_t);
};
extern "C" const GxSink* mkw_renderer_sink();
extern "C" void gx_overlay_begin(uint32_t* copyFrom, uint32_t* copySize);
extern "C" void gx_overlay_end(void);
extern "C" void dirty_mark(uint32_t, uint32_t);

// ---- the settings
#define FILE_AT PS3_USRDIR "/settings.txt"
namespace {
const char *const OFF_ON[] = {"Off", "On"}, *const ACTS[] = {"Nothing", "A (go)", "B (brake, drift)", "X (look back)", "Y (not used)", "Z (look back)", "L (item)", "R (brake, drift)", "Steer gently, D-pad"}, *const MOVES[] = {"Left stick", "D-pad", "D-pad, swapped"}, *const STUFF[] = {"Off", "On", "Music only"}, *const FOUR[] = {"30 fps", "60 fps"};
struct Setting { const char *key, *name; int low, high, step, standard; const char* const* names; };
const Setting SETTINGS[S_COUNT] = {
    {"volume", "Volume", 0, 100, 5, 100, nullptr},
    {"cross", "Cross", 0, 8, 1, ACT_A, ACTS}, {"circle", "Circle", 0, 8, 1, ACT_B, ACTS}, {"square", "Square", 0, 8, 1, ACT_L, ACTS}, {"triangle", "Triangle", 0, 8, 1, ACT_X, ACTS},
    {"l1", "L1", 0, 8, 1, ACT_L, ACTS}, {"r1", "R1", 0, 8, 1, ACT_R, ACTS}, {"l2", "L2", 0, 8, 1, ACT_L, ACTS}, {"r2", "R2", 0, 8, 1, ACT_R, ACTS},
    {"dead_zone", "Stick dead zone", 5, 50, 1, 14, nullptr},
    {"vibration", "Vibration", 0, 1, 1, 1, OFF_ON}, {"vibration_strength", "Vibration strength", 10, 100, 10, 100, nullptr}, {"move_with", "Steer with", 0, 2, 1, 0, MOVES},
    {"my_stuff", "My Stuff", 0, 2, 1, 1, STUFF}, {"four_players", "3 and 4 players", 0, 1, 1, 0, FOUR}};
// Without A and B nobody gets through the menus: they always stay on a button
const int NEEDED[] = {ACT_A, ACT_B};
int holders(int act) { int n = 0; for (int i = S_CROSS; i <= S_R2; i++) n += set[i] == act; return n; }
bool needed(int act) { for (int a : NEEDED) if (a == act) return true; return false; }
void giveOn(int id, int act) {  // button id lost act: if no other has it, the one with id's new action takes it, or one that can be spared
    if (!needed(act) || holders(act)) return;
    for (int i = S_CROSS; i <= S_R2; i++) if (i != id && set[i] == set[id]) { set[i] = act; return; }
    for (int i = S_CROSS; i <= S_R2; i++) if (i != id && (!needed(set[i]) || holders(set[i]) > 1)) { set[i] = act; return; }
}
void standard(int i) { set[i] = SETTINGS[i].standard; }
// The buttons in the game's own words are drawn as the player's: the first of the PS3's that does it
int s_shown[WII_KINDS];
void showButtons() {
    static const int pad[] = {PAD_CROSS, PAD_CIRCLE, PAD_SQUARE, PAD_TRIANGLE, PAD_L1, PAD_R1, PAD_L2, PAD_R2}; int now[WII_KINDS] = {};
    const auto one = [&](int act) { for (int i = S_CROSS; i <= S_R2; i++) if (set[i] == act) return pad[i - S_CROSS]; return int(PAD_NONE); };
    now[WII_A] = now[WII_TWO] = one(ACT_A); now[WII_B] = now[WII_ONE] = one(ACT_B); now[WII_PLUS] = PAD_START;
    if (memcmp(now, s_shown, sizeof now)) { memcpy(s_shown, now, sizeof now); g_pad_pictures_asked++; }
}
void apply() { showButtons(); const float v = set[S_VOLUME] / 100.0f; ps3_sound_volume(v * v); }
void save() {
    FILE* f = fopen(FILE_AT ".part", "wb"); if (!f) return;
    for (int i = 0; i < S_COUNT; i++) fprintf(f, "%s %d\n", SETTINGS[i].key, set[i]);
    if (!fclose(f)) { remove(FILE_AT); rename(FILE_AT ".part", FILE_AT); }
}
}
int set[S_COUNT];
extern "C" int pad_picture_for(int wii) { return wii >= 0 && wii < WII_KINDS ? s_shown[wii] : PAD_NONE; }
void settings_load() {
    for (int i = 0; i < S_COUNT; i++) standard(i);
    if (FILE* f = fopen(FILE_AT, "rb")) {
        char line[128], key[64]; int v;
        while (fgets(line, sizeof line, f)) if (sscanf(line, "%63s %d", key, &v) == 2) for (int i = 0; i < S_COUNT; i++) if (!strcmp(key, SETTINGS[i].key) && v >= SETTINGS[i].low && v <= SETTINGS[i].high) set[i] = v;
        fclose(f);
    }
    for (int a : NEEDED) if (!holders(a)) { ps3_log("[menu] action %d was on no button: the buttons are reset\n", a); for (int i = S_CROSS; i <= S_R2; i++) standard(i); break; }
    apply();
}
int settings_language() { return 1; }

// ---- what is drawn: rectangles out of two pictures. One is made here (letters to fall back on, a white spot, round shapes), the
// other is the game's own font, read from the player's disc. Places are of a screen of 1280 x 720
namespace {
constexpr uint32_t CORNERS = 0x9C280000u, LIST_BYTES = 192u << 10, OURS = 0x9C400000u, GAMES = 0x9C420000u;  // behind the ring of gx_front.cpp
enum { LISTS = 4, MOST = 4000, SIDE = 512, BATCHES = 256, ROUND_X = 4, RING_X = 80, ROUND_Y = 340, ROUND = 64 };
struct Corner { int16_t x, y; uint32_t color; uint16_t u, v; };
static_assert(sizeof(Corner) == 12 && MOST * 4 * sizeof(Corner) <= LIST_BYTES);
// The cards of the start menu are in color; they lie where the game's memory is, which is not in use yet
constexpr uint32_t CARDS = 0x90100000u, CARD_W = 352, CARD_H = 528, CARD_BYTES = CARD_W * CARD_H * 4; enum { CARD = 2, CARD_MOST = 4, MIIS_SMALL = CARD + CARD_MOST, MIIS_BIG, PICTURES = MIIS_BIG + 2 };
struct Picture { uint32_t at; uint16_t w, h; bool color; } s_picture[PICTURES] = {{OURS, SIDE, SIDE}, {GAMES, 256, 512},
    {CARDS, CARD_W, CARD_H, true}, {CARDS + CARD_BYTES, CARD_W, CARD_H, true}, {CARDS + 2 * CARD_BYTES, CARD_W, CARD_H, true}, {CARDS + 3 * CARD_BYTES, CARD_W, CARD_H, true},
    {0x9C440000u, 512, 512, true}, {0x9C540000u, 256, 256, true}, {0x9C580000u, 256, 256, true}};  // menu_miis.h
struct Batch { uint32_t picture, first, count; };
struct List { Batch batch[BATCHES]; uint32_t batches; } s_list[LISTS];
Corner* s_to; List* s_now; uint32_t s_n;
std::atomic<int> s_newest{-1}, s_playing{-1}, s_before{-1};

// A list is laid out: shapes and pictures are kept by the renderer, which has to hear that these are others
void ready(int k) { dirty_mark(CORNERS + uint32_t(k) * LIST_BYTES, s_n * uint32_t(sizeof(Corner))); s_newest.store(k, std::memory_order_release); }

// a place in a picture, drawn from color c above to d below
void put(uint32_t picture, float x, float y, float w, float h, float u, float v, float uw, float vh, uint32_t c, uint32_t d) {
    if (s_n + 4 > MOST * 4) return;
    if (!s_now->batches || s_now->batch[s_now->batches - 1].picture != picture) { if (s_now->batches == BATCHES) return; s_now->batch[s_now->batches++] = {picture, s_n, 0}; }
    const float ku = 32768.0f / s_picture[picture].w, kv = 32768.0f / s_picture[picture].h; const auto at = [](float a) { return int16_t(a * 8); };
    const int16_t l = at(x), r = at(x + w), t = at(y), b = at(y + h); const uint16_t ul = uint16_t(u * ku), ur = uint16_t((u + uw) * ku), vt = uint16_t(v * kv), vb = uint16_t((v + vh) * kv);
    Corner* const p = s_to + s_n; p[0] = {l, t, c, ul, vt}; p[1] = {r, t, c, ur, vt}; p[2] = {r, b, d, ur, vb}; p[3] = {l, b, d, ul, vb}; s_n += 4; s_now->batch[s_now->batches - 1].count += 4;
}
void box(float x, float y, float w, float h, uint32_t c, uint32_t d) { put(0, x, y, w, h, 84, FONT_RING + 4, 6, 6, c, d); }
void box(float x, float y, float w, float h, uint32_t c) { box(x, y, w, h, c, c); }
uint32_t mix(uint32_t a, uint32_t b, float t) { uint32_t o = 0; for (int s = 0; s < 32; s += 8) o |= uint32_t(float(a >> s & 255) * (1 - t) + float(b >> s & 255) * t) << s; return o; }
// a box with round corners of radius r
void round(float x, float y, float w, float h, float r, uint32_t c, uint32_t d) {
    constexpr float R = ROUND / 2; const uint32_t m = mix(c, d, r / h), n = mix(c, d, 1 - r / h);
    put(0, x, y, r, r, ROUND_X, ROUND_Y, R, R, c, m); put(0, x + w - r, y, r, r, ROUND_X + R, ROUND_Y, R, R, c, m);
    put(0, x, y + h - r, r, r, ROUND_X, ROUND_Y + R, R, R, n, d); put(0, x + w - r, y + h - r, r, r, ROUND_X + R, ROUND_Y + R, R, R, n, d);
    box(x + r, y, w - 2 * r, r, c, m); box(x + r, y + h - r, w - 2 * r, r, n, d); if (h > 2 * r) box(x, y + r, w, h - 2 * r, m, n);
}
void outline(float x, float y, float w, float h, float r, uint32_t c) {
    constexpr float R = ROUND / 2; const float t = r * 5 / R;
    put(0, x, y, r, r, RING_X, ROUND_Y, R, R, c, c); put(0, x + w - r, y, r, r, RING_X + R, ROUND_Y, R, R, c, c);
    put(0, x, y + h - r, r, r, RING_X, ROUND_Y + R, R, R, c, c); put(0, x + w - r, y + h - r, r, r, RING_X + R, ROUND_Y + R, R, R, c, c);
    box(x + r, y, w - 2 * r, t, c); box(x + r, y + h - t, w - 2 * r, t, c); box(x, y + r, t, h - 2 * r, c); box(x + w - t, y + r, t, h - 2 * r, c);
}

// ---- letters
struct Letter { float u, v, w, h, left, top, step; };  // in ems
Letter s_letters[95]; uint32_t s_font;
void ourLetters() { for (int i = 0; i < 95; i++) { const short* a = font_at[i]; constexpr float k = 1.0f / FONT_SIZE; s_letters[i] = {float(a[0]), float(a[1]), float(a[2]), FONT_HIGH, a[4] * k, 0, a[3] * k / 16}; } s_font = 0; }
const Letter* letter(char c) { return c >= 32 && c < 127 ? &s_letters[c - 32] : nullptr; }
float scale() { return s_font ? 1.0f / 27 : 1.0f / FONT_SIZE; }
float wide(const char* s, float size) { float w = 0; for (; *s; s++) if (const Letter* l = letter(*s)) w += l->step; return w * size; }
void text(float x, float y, float size, const char* s, uint32_t c, uint32_t d) {  // y: the top of the line
    const float k = scale() * size;
    for (; *s; s++) if (const Letter* l = letter(*s)) { if (*s != ' ') put(s_font, x + l->left * size, y, l->w * k, l->h * k, l->u, l->v, l->w, l->h, c, d); x += l->step * size; }
}
void text(float x, float y, float size, const char* s, uint32_t c) { text(x, y, size, s, c, c); }
void edged(float x, float y, float size, const char* s, uint32_t c, uint32_t d, uint32_t edge, float e) {  // with an edge all around
    static const float to[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-.7f, -.7f}, {.7f, -.7f}, {-.7f, .7f}, {.7f, .7f}};
    for (auto& t : to) text(x + t[0] * e, y + t[1] * e, size, s, edge);
    text(x, y, size, s, c, d);
}
void pictures() {  // ours: four bits a dot, in tiles of 8 x 8
    uint8_t* const to = ram(OURS); std::memset(to, 0, SIDE * SIDE / 2);
    const auto dot = [&](uint32_t x, uint32_t y, uint32_t v) { to[(y / 8 * (SIDE / 8) + x / 8) * 32 + y % 8 * 4 + x % 8 / 2] |= uint8_t(v << (x & 1 ? 0 : 4)); };
    uint32_t n = 0; for (uint32_t i = 0; i < sizeof font_runs; i++) for (int k = font_runs[i] >> 4; k >= 0 && n < SIDE * SIDE; k--, n++) if (n / SIDE < FONT_ROWS) dot(n % SIDE, n / SIDE, font_runs[i] & 15);
    for (int y = 0; y < ROUND; y++) for (int x = 0; x < ROUND; x++) {
        const float a = float(x) + .5f - ROUND / 2, b = float(y) + .5f - ROUND / 2, in = ROUND / 2 - sqrtf(a * a + b * b), edge = 5.5f - in;
        const auto part = [](float v) { return uint32_t((v < 0 ? 0 : v > 1 ? 1 : v) * 15 + .5f); };
        dot(uint32_t(ROUND_X + x), uint32_t(ROUND_Y + y), part(in + .5f)); dot(uint32_t(RING_X + x), uint32_t(ROUND_Y + y), part((in + .5f < edge ? in + .5f : edge)));
    }
    ourLetters(); dirty_mark(OURS, SIDE * SIDE / 2);
}

#include "menu_miis.h"

enum { DO_BACK = 100, DO_STANDARD };
struct Tab { const char* name; short rows[12]; const char* note; };
Tab TABS[] = {
    {"Game", {S_VOLUME, S_RUMBLE, S_RUMBLE_SIZE, S_DEAD, S_MOVE, DO_STANDARD, DO_BACK, -1}, "The D-pad does tricks and wheelies. Swapped, the left stick does them."},
    {"Buttons", {S_CROSS, S_CIRCLE, S_SQUARE, S_TRIANGLE, S_L1, S_R1, S_L2, S_R2, DO_STANDARD, DO_BACK, -1}, "The names are a GameCube controller's. To drift, hold the brake while you go."},
    {"Miis", {-1}, nullptr}}; enum { MII_TAB = 2 };
const bool s_ofPack = pack_start && (TABS[0] = Tab{"Game", {S_VOLUME, S_RUMBLE, S_RUMBLE_SIZE, S_DEAD, S_MOVE, S_FOUR, S_STUFF, DO_STANDARD, DO_BACK, -1}, "My Stuff: your own files in RetroRewind6/MyStuff, from the next start on."}, true);
constexpr int TAB_COUNT = sizeof TABS / sizeof *TABS;
int s_tab, s_row;
int rows() { int n = 0; while (TABS[s_tab].rows[n] >= 0) n++; return n; }
void close() { menu_open = false; save(); if (s_miiOpen) { s_miiOpen = false; mii_draw_end(); } }

void paint() {
    int k = 0; while (k == s_newest.load() || k == s_playing.load() || k == s_before.load()) k++;  // three can be taken, there are four
    s_to = reinterpret_cast<Corner*>(ram(CORNERS + uint32_t(k) * LIST_BYTES)); s_n = 0; s_now = &s_list[k]; s_now->batches = 0;
    // the colors of the game's own pause menu
    constexpr uint32_t WHITE = 0xFFFFFFFFu, TEAL = 0x3FA9ABEEu, DARK = 0x505058FFu, BLUE = 0x2E6FF0FFu, SKY = 0x4FA8F0FFu, YELLOW = 0xFFE24AFFu, SHADE = 0x00000050u;
    box(0, 0, 1280, 720, 0x00000048u);
    round(146, 92, 996, 576, 36, SHADE, SHADE); round(142, 84, 996, 576, 36, TEAL, TEAL); outline(148, 90, 984, 564, 31, WHITE);
    edged(176, 34, 66, "Settings", SKY, BLUE, 0x00000030u, 9); edged(176, 32, 66, "Settings", SKY, BLUE, WHITE, 6);
    float x = 560; for (int i = 0; i < TAB_COUNT; i++) {
        const float w = wide(TABS[i].name, 27) + 44; if (i == s_tab) round(x, 108, w, 42, 21, WHITE, 0xBFE4FFFFu);
        text(x + 22, 111, 27, TABS[i].name, i == s_tab ? DARK : WHITE); x += w + 12;
    }
    text(516, 111, 27, "L1", YELLOW); text(x + 6, 111, 27, "R1", YELLOW);
    const float h = 41, size = 26; float y = 164; const int n = rows();
    for (int i = 0; i < n; i++, y += h) {
        const int id = TABS[s_tab].rows[i]; const bool on = i == s_row;
        if (on) { round(168, y + 2, 944, h, 20, SHADE, SHADE); round(166, y - 1, 948, h, 20, 0x6FE6FFFFu, 0x3C78E0FFu); round(170, y + 3, 940, h - 8, 16, WHITE, 0xA9C4F2FFu); }
        const uint32_t c = on ? DARK : WHITE; const float ty = y + (h - 2 - size * 32 / 27) / 2;
        text(196, ty, size, id == DO_BACK ? "Back" : id == DO_STANDARD ? "Reset this page" : SETTINGS[id].name, c);
        if (id >= S_COUNT) continue;
        const Setting& q = SETTINGS[id]; char v[48]; if (q.names) snprintf(v, sizeof v, "%s", q.names[set[id] - q.low]); else snprintf(v, sizeof v, "%d%%", set[id]);
        const float w = wide(v, size);
        if (q.names) { text(1070 - w, ty, size, v, c); if (on) { text(1070 - w - 26, ty, size, "<", BLUE); text(1078, ty, size, ">", BLUE); } }
        else {
            const float part = float(set[id] - q.low) / float(q.high - q.low), my = y + h / 2 - 2; text(1084 - w, ty, size, v, c);
            round(740, my - 5, 240, 10, 5, on ? 0x8FA6C8FFu : 0x1F6F78FFu, on ? 0x8FA6C8FFu : 0x1F6F78FFu); if (part > .05f) round(740, my - 5, 240 * part, 10, 5, YELLOW, 0xFFB52AFFu);
            round(740 + 240 * part - 11, my - 11, 22, 22, 11, BLUE, BLUE); round(740 + 240 * part - 8, my - 8, 16, 16, 8, WHITE, 0xD8E8FFFFu);
        }
    }
    if (s_tab == MII_TAB) miiPaint(WHITE, DARK, BLUE, YELLOW, SHADE);
    if (TABS[s_tab].note) text(196, y + 6, 23, TABS[s_tab].note, 0xE8FFFFFFu);
    const char* const keys = s_tab == MII_TAB ? miiKeys() : "Cross: choose    Circle: back    Left / Right: change"; text(640 - wide(keys, 22) / 2, 618, 22, keys, WHITE);
    ready(k);
}

// ---- short messages in the corner while the game goes on, from any thread
struct Note { char text[96]; uint32_t color; uint64_t until; } s_note[4]; pthread_mutex_t s_notes = PTHREAD_MUTEX_INITIALIZER;
struct Hold { Hold() { pthread_mutex_lock(&s_notes); } ~Hold() { pthread_mutex_unlock(&s_notes); } };
size_t kind(const char* s) { size_t n = 0; while (s[n] && (s[n] < '0' || s[n] > '9')) n++; return n; }  // "Ping: 16" takes the place of "Ping: 17"
std::atomic<bool> s_told{false};
// Laid out only when one comes or goes. False: there is nothing to show
bool paintNotes() {
    static bool any; bool anew = s_told.exchange(false); Hold hold; const uint64_t now = ticks(); int n = 0;
    for (Note& m : s_note) if (m.text[0]) { if (now >= m.until) { m.text[0] = 0; anew = true; } else n++; }
    if (!anew) return any;
    any = n > 0; if (!any) return false;
    int k = 0; while (k == s_newest.load() || k == s_playing.load() || k == s_before.load()) k++;
    s_to = reinterpret_cast<Corner*>(ram(CORNERS + uint32_t(k) * LIST_BYTES)); s_n = 0; s_now = &s_list[k]; s_now->batches = 0;
    float y = 40; for (const Note& m : s_note) if (m.text[0]) { const float w = wide(m.text, 22) + 28; round(52, y, w, 34, 15, 0x00000080u, 0x00000080u); text(66, y + 4, 22, m.text, m.color); y += 40; }
    ready(k); return true;
}
}
void menu_note(const char* text, uint32_t ms, uint32_t color) {
    Hold hold; Note* to = nullptr; const size_t n = kind(text);
    for (Note& m : s_note) if (m.text[0] && kind(m.text) == n && !strncmp(m.text, text, n)) to = &m;
    if (!to) for (Note& m : s_note) if (!m.text[0]) { to = &m; break; }
    if (!to) { to = s_note; for (Note& m : s_note) if (m.until < to->until) to = &m; }  // the one that would go first
    if (!to->text[0] || strncmp(to->text, text, sizeof to->text - 1) || to->color != color) s_told = true;
    size_t k = 0; for (; text[k] && text[k] != '\n' && k < sizeof to->text - 1; k++) to->text[k] = text[k]; to->text[k] = 0;
    to->color = color; to->until = ticks() + uint64_t(TICKS) * (ms > 20000 ? 20000 : ms) / 1000;
}
bool menu_open;
static bool s_choosing, s_notes_up; static unsigned s_held;
void menu_input(unsigned held) {
    if (s_choosing) { s_held = held; return; }
    static bool made; static unsigned was; static int again; unsigned hit = held & ~was; was = held;
    if (hit & M_OPEN) { if (menu_open) close(); else { if (!made) { made = true; pictures(); } menu_open = true; s_row = 0; } hit = 0; }
    if (!menu_open && (s_told.load() || s_notes_up)) {
        if (!made) { made = true; pictures(); }
        if ((s_notes_up = paintNotes())) return;
    }
    if (!menu_open) { if (s_newest.load(std::memory_order_relaxed) >= 0) s_newest.store(-1, std::memory_order_release); return; }
    if (held & 15) { if (hit & 15) again = 24; else if (--again <= 0) { hit |= held & 15; again = 5; } }
    if (s_tab == MII_TAB && miiInput(hit)) { s_told = true; paint(); return; }
    if (hit & (M_PREV | M_NEXT)) { s_tab = (s_tab + (hit & M_NEXT ? 1 : TAB_COUNT - 1)) % TAB_COUNT; s_row = 0; hit = 0; }
    const int n = rows(); if (n && hit & M_UP) s_row = (s_row + n - 1) % n; if (n && hit & M_DOWN) s_row = (s_row + 1) % n;
    const int id = s_tab == MII_TAB ? -1 : TABS[s_tab].rows[s_row];
    if (id < 0) {} else if (id < S_COUNT) {
        const Setting& q = SETTINGS[id]; int v = set[id];
        if (hit & M_RIGHT || (hit & M_OK && q.names)) v += q.step; else if (hit & M_LEFT) v -= q.step;
        const int before = set[id]; set[id] = v < q.low ? q.names ? q.high : q.low : v > q.high ? q.names ? q.low : q.high : v;
        if (id >= S_CROSS && id <= S_R2 && set[id] != before) giveOn(id, before);
    } else if (hit & M_OK) { if (id == DO_BACK) close(); else for (int i = 0; TABS[s_tab].rows[i] >= 0; i++) if (TABS[s_tab].rows[i] < S_COUNT) standard(TABS[s_tab].rows[i]); }
    if (hit & M_BACK) close();
    if (hit) apply();
    if (menu_open) paint();
    s_told = true;  // once it is closed the messages are laid out again, or its picture goes
}

void menu_play() {
    if (s_newest.load(std::memory_order_relaxed) < 0 && s_playing.load(std::memory_order_relaxed) < 0) return;
    s_before.store(s_playing.load()); int k;
    do s_playing.store(k = s_newest.load()); while (s_newest.load() != k);  // once it says so, nobody writes to that list
    if (k < 0) return;
    const GxSink& s = *mkw_renderer_sink();
    const auto bp = [&](uint32_t r, uint32_t v) { s.load_bp(s.ctx, r << 24 | (v & 0xFFFFFFu)); };
    const auto xf = [&](uint16_t a, uint32_t v) { s.load_xf(s.ctx, a, &v, 1); };
    const auto xff = [&](uint16_t a, std::initializer_list<float> v) { uint32_t w[16]; unsigned n = 0; for (float f : v) std::memcpy(&w[n++], &f, 4); s.load_xf(s.ctx, a, w, n); };
    uint32_t from, size; gx_overlay_begin(&from, &size);
    const uint32_t x = from & 1023, y = from >> 10 & 1023, w = (size & 1023) + 1, h = (size >> 10 & 1023) + 1;
    bp(0x20, (x + 342) << 12 | (y + 342)); bp(0x21, (x + w + 341) << 12 | (y + h + 341)); bp(0x59, 171 << 10 | 171);
    bp(0x00, 1 | 1 << 4 | 1 << 10);                                  // one texture coordinate, one color, two steps, both sides
    bp(0x10, 0); bp(0x11, 0);
    bp(0x40, 0); bp(0x41, 1 | 1 << 3 | 5 << 5 | 4 << 8); bp(0x42, 0);  // no depth; drawn over what is there by its alpha
    bp(0xF1, 0); bp(0xF3, 7 << 16 | 7 << 19); bp(0xF5, 0); bp(0xF6, 1 << 2); bp(0xF7, 2 | 3 << 2);
    bp(0x28, 1 << 6);
    bp(0xC2, 15 << 12 | 0 << 8 | 10 << 4 | 15 | 1 << 19);            // times the corners' color
    bp(0xC3, 7 << 13 | 0 << 10 | 5 << 7 | 7 << 4 | 1 << 19);
    s.load_cp(s.ctx, 0x50, 1 << 9 | 1 << 13); s.load_cp(s.ctx, 0x60, 1);
    s.load_cp(s.ctx, 0x77, 3 << 1 | 3 << 4 | 1 << 13 | 5 << 14 | 1 << 21 | 2 << 22 | 15u << 25 | 1 << 30);  // 16-bit places in eighths, 16-bit texture coordinates
    s.load_cp(s.ctx, 0x87, 0x80000000u); s.load_cp(s.ctx, 0x97, 0);
    const uint32_t index = 0x3C << 6;
    s.load_cp(s.ctx, 0x30, index); s.load_cp(s.ctx, 0x40, 0); xf(0x1018, index); xf(0x1019, 0);
    xff(0x0000, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}); xff(0x00F0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
    xf(0x1008, 0x11); xf(0x1009, 1); xf(0x100E, 1); xf(0x1010, 1); xf(0x1012, 0); xf(0x103F, 1); xf(0x1040, 5 << 7);
    xff(0x101A, {w / 2.0f, h / -2.0f, 16777215.0f, x + w / 2.0f + 342, y + h / 2.0f + 342, 16777215.0f});
    xff(0x1020, {2 / 1280.0f, -1, -2 / 720.0f, 1, -1, -0.5f}); xf(0x1026, 1);
    const auto color = [&](uint32_t r, uint32_t c) { bp(r, (c >> 24) | (c & 255) << 12); for (int n = 0; n < 3; n++) bp(r + 1, (c >> 8 & 255) | (c >> 16 & 255) << 12); };
    color(0xE2, 0xFFFFFF00u); color(0xE4, 0xFFFFFFFFu);
    const List& l = s_list[k];
    for (uint32_t i = 0; i < l.batches; i++) {
        const Batch& b = l.batch[i]; const Picture& t = s_picture[b.picture];
        bp(0xC0, t.color ? 15 << 12 | 15 << 8 | 15 << 4 | 8 | 1 << 19 : 2 << 12 | 4 << 8 | 8 << 4 | 15 | 1 << 19);  // the texture itself, or it chooses between two colors
        bp(0xC1, t.color ? 7 << 13 | 7 << 10 | 7 << 7 | 4 << 4 | 1 << 19 : 1 << 13 | 2 << 10 | 4 << 7 | 7 << 4 | 1 << 19);
        bp(0x80, 1 << 4 | 4 << 5); bp(0x84, 0); bp(0x88, uint32_t(t.w - 1) | uint32_t(t.h - 1) << 10 | (t.color ? 6u << 20 : 0)); bp(0x94, (t.at & 0x1FFFFFFFu) >> 5);
        bp(0x30, t.w - 1u); bp(0x31, t.h - 1u);
        for (uint32_t done = 0; done < b.count;) {
            const uint32_t n = b.count - done < 2048 ? b.count - done : 2048;
            s.draw(s.ctx, 0x80, 7, uint16_t(n), ram(CORNERS + uint32_t(k) * LIST_BYTES + (b.first + done) * uint32_t(sizeof(Corner))), sizeof(Corner)); done += n;
        }
    }
    gx_overlay_end();
}

// ---- the start: which version to play
namespace {
std::atomic<int> s_front{0};  // 1: the graphics thread shows it
constexpr float WIDE = 312, HIGH = 468, BETWEEN = 72;
void middle(float x, float y, float size, const std::string& s, uint32_t c, uint32_t d) { text(x - wide(s.c_str(), size) / 2, y, size, s.c_str(), c, d); }
uint32_t faint(uint32_t c, float a) { return (c & ~255u) | uint32_t(float(c & 255) * a); }
bool s_card[CARD_MOST];
void cards(size_t n) {
    for (size_t i = 0; i < n && i < CARD_MOST; i++) { char p[128]; snprintf(p, sizeof p, PS3_USRDIR "/card%u.bin", unsigned(i)); if (FILE* f = fopen(p, "rb")) { s_card[i] = fread(ram(s_picture[CARD + i].at), 1, CARD_BYTES, f) == CARD_BYTES; fclose(f); } }
}
bool online(const Version& v) { static const bool files = !access(PS3_USRDIR "/net/ready.txt", F_OK); return files && v.here && !v.program.empty(); }  // it can play over the network
int s_song = -1;  // whose song plays
std::string songOf(const Version& v) { return v.song.empty() ? std::string() : (v.program.empty() ? PS3_USRDIR "/disc/files" : PS3_USRDIR "/pack") + v.song; }
int songs(const std::vector<Version>& all) { int n = 0; for (const Version& v : all) n += !v.song.empty() && !v.tune.empty(); return n; }
void paintSongs(const std::vector<Version>& all) {  // in the corner: the one that plays, and those whose pack is not there yet in grey
    float y = 24; if (songs(all) < 2) return;
    for (size_t i = 0; i < all.size(); i++) {
        const Version& v = all[i]; if (v.song.empty() || v.tune.empty()) continue;
        const bool on = int(i) == s_song; const std::string says = v.here ? v.tune : v.tune + " (" + v.name + ")"; float size = 18; while (size > 12 && wide(says.c_str(), size) > 214) size -= 1;
        round(990, y, 250, 30, 15, on ? 0x3FA0FFFFu : v.here ? 0xFFFFFFD0u : 0xB4BCC8A0u, on ? 0x1F6CFFFFu : v.here ? 0xE4EEFFD0u : 0xA2ABB9A0u); if (on) outline(990, y, 250, 30, 15, 0xFFFFFFFFu);
        middle(1115, y + 5 + (18 - size) / 2, size, says, on ? 0xFFFFFFFFu : v.here ? 0x24407CFFu : 0x5A6577C0u, on ? 0xFFFFFFFFu : v.here ? 0x24407CFFu : 0x5A6577C0u); y += 35;
    }
}
void paintChoice(const std::vector<Version>& all, float at, float now, float dark, const char* note) {
    int k = 0; while (k == s_newest.load() || k == s_playing.load() || k == s_before.load()) k++;
    s_to = reinterpret_cast<Corner*>(ram(CORNERS + uint32_t(k) * LIST_BYTES)); s_n = 0; s_now = &s_list[k]; s_now->batches = 0;
    constexpr uint32_t WHITE = 0xFFFFFFFFu, INK = 0x24407CFFu; static const uint32_t TOP[] = {0xD8453CFFu, 0x3F7FE0FFu, 0x35A877FFu, 0x8A55CCFFu}, LOW[] = {0x7A1420FFu, 0x17337EFFu, 0x0F5548FFu, 0x3E1F78FFu};
    box(0, 0, 1280, 360, 0xA9C6F0FFu, 0xF2F8FFFFu); box(0, 360, 1280, 360, 0xF2F8FFFFu, 0xA9C6F0FFu);
    for (int y = 0; y < 720; y += 8) box(0, float(y), 1280, 3, 0xFFFFFF50u);  // fine lines, as on a Wii
    middle(640, 34, 42, "Which game would you like to play?", INK, INK); paintSongs(all);
    const float n = float(all.size()), step = WIDE + BETWEEN, all_ = n * step - BETWEEN, from = all_ <= 1240 ? 640 - all_ / 2 : 640 - WIDE / 2 - at * step;
    for (size_t i = 0; i < all.size(); i++) {
        float near = 1 - fabsf(float(i) - at); if (near < 0) near = 0;
        const float big = .86f + .14f * near, w = WIDE * big, h = HIGH * big, x = from + float(i) * step + (WIDE - w) / 2, y = 102 + (HIGH - h) / 2, r = 23 * big, mid = x + w / 2, glow = near * (.7f + .3f * sinf(now * 3.2f));
        if (near > 0) for (int g = 3; g; g--) round(x - 5 * float(g), y - 5 * float(g), w + 10 * float(g), h + 10 * float(g), r + 5 * float(g), faint(0x3FA0FFFFu, .22f * glow), faint(0x1F6CFFFFu, .22f * glow));
        round(x + 4, y + 9, w, h, r, 0x1A305060u, 0x1A305060u);
        const float light = (all[i].here ? 1.0f : .5f) * (.72f + .28f * near); const uint32_t c = uint32_t(255 * light) * 0x01010100u | 255u;
        if (i < CARD_MOST && s_card[i]) put(uint32_t(CARD + i), x, y, w, h, 0, 0, CARD_W, CARD_H, c, c);
        else { round(x, y, w, h, r, mix(0x10152AFFu, TOP[i & 3], light), mix(0x0A0D1CFFu, LOW[i & 3], light)); }
        outline(x - 1, y - 1, w + 2, h + 2, r + 1, near > .5f ? WHITE : 0xE6F0FFC0u);
        if (!all[i].here || !all[i].program.empty()) {  // on the card, at its foot
            const bool here = all[i].here; const char* const says = here ? "Online coming soon" : all[i].get ? "Press X to download" : "Please install"; const float ts = 23 * big, pw = wide(says, ts) + 58 * big, py = y + h - 54;
            round(mid - pw / 2, py, pw, 38, 19, here ? 0x2F7FD6FFu : 0xE08A1EFFu, here ? 0x1B5CA8FFu : 0xB8620AFFu); outline(mid - pw / 2, py, pw, 38, 19, WHITE);
            round(mid - pw / 2 + 15, py + 12, 14, 14, 7, WHITE, WHITE); text(mid - pw / 2 + 36 * big, py + 5 + (23 - ts) / 2, ts, says, WHITE);
        }
        float size = 30 + 6 * near; while (size > 20 && wide(all[i].name.c_str(), size) > WIDE + BETWEEN - 16) size -= 1;
        middle(mid, 584, size, all[i].name, faint(INK, .6f + .4f * near), faint(INK, .6f + .4f * near));
        middle(mid, 626, 21, all[i].here ? all[i].about : "Not installed", faint(INK, .5f + .3f * near), faint(INK, .5f + .3f * near));
    }
    if (*note) { const float w = wide(note, 24) + 60; round(640 - w / 2, 300, w, 46, 23, 0x10203CE8u, 0x10203CE8u); middle(640, 308, 24, note, WHITE, WHITE); }
    std::string help = "Left / Right: choose    Cross: play"; if (online(all[size_t(at + .5f)])) help += "    Triangle: online account"; if (songs(all) > 1) help += "    R1: music"; middle(640, 674, 22, help, INK, INK);
    if (dark > 0) box(0, 0, 1280, 720, uint32_t(255 * (dark > 1 ? 1 : dark)));
    ready(k);
}
}
// The game goes on behind the window, and the graphics thread hears the answer
volatile bool menu_asking; static volatile bool s_wanted;
bool menu_ask_account(const char* question) {
    if (menu_asking || s_wanted) return true;
    menu_asking = true;
    const s32 e = msgDialogOpen2(msgType(MSG_DIALOG_NORMAL | MSG_DIALOG_BTN_TYPE_YESNO), question,
        [](msgButton b, void*) { s_wanted = b == MSG_DIALOG_BTN_YES; menu_asking = false; }, nullptr, nullptr);
    if (e) { menu_asking = false; ps3_log("[net] no window for the account: %x\n", unsigned(e)); } return !e;
}
bool menu_account_wanted() { return s_wanted; }
extern "C" void rsx_wait_idle(void);
bool menu_front() {
    if (s_front.load(std::memory_order_acquire) == 2) { rsx_wait_idle(); s_front.store(3); for (;;) usleep(100000); }  // another program comes: nothing may be under way
    if (s_front.load(std::memory_order_acquire) != 1) return false;
    const GxSink& s = *mkw_renderer_sink(); uint32_t a, b; gx_overlay_begin(&a, &b);
    const auto bp = [&](uint32_t r, uint32_t v) { s.load_bp(s.ctx, r << 24 | (v & 0xFFFFFFu)); };
    bp(0x49, 0); bp(0x4A, 639 | 479 << 10); bp(0x43, 0); menu_play();
    bp(0x40, 7 << 1 | 1); bp(0x41, 0x18); bp(0x4B, 0); bp(0x4D, 40); bp(0x4E, 256); bp(0x4F, 0); bp(0x50, 0); bp(0x51, 0xFFFFFF); bp(0x52, 0x4800);
    gx_overlay_end(); return true;
}
#define CHOSEN_AT PS3_USRDIR "/data/version.txt"
#define SONG_AT PS3_USRDIR "/data/song.txt"
void menu_choose(const std::vector<Version>& all) {
    if (all.size() < 2) return;
    int now = 0, test = -1; if (FILE* f = fopen(CHOSEN_AT, "r")) { if (fscanf(f, "%d", &now) != 1 || now < 0 || now >= int(all.size())) now = 0; fclose(f); }
    if (FILE* f = fopen(PS3_USRDIR "/debug/version.txt", "r")) { if (fscanf(f, "%d", &test) != 1 || test >= int(all.size())) test = -1; fclose(f); }  // for tests nobody plays
    if (test < 0) {
        pictures(); cards(all.size()); s_choosing = true; s_song = -1; if (FILE* f = fopen(SONG_AT, "r")) { if (fscanf(f, "%d", &s_song) != 1 || s_song < 0 || s_song >= int(all.size()) || !all[size_t(s_song)].here || all[size_t(s_song)].song.empty()) s_song = -1; fclose(f); }
        for (size_t i = all.size(); i-- && s_song < 0;) if (all[i].here && !all[i].song.empty()) s_song = int(i);  // nothing chosen yet: a pack's before the disc's
        if (s_song >= 0) song_start(songOf(all[size_t(s_song)]).c_str());
        float at = float(now), dark = 1; const uint64_t from = ticks(); unsigned was = ~0u; bool go = false; const char* note = "";
        for (;;) {
            const float t = float(ticks() - from) / float(TICKS); paintChoice(all, at, t, dark, note); s_front.store(1, std::memory_order_release);
            usleep(16000); input_field(); const unsigned hit = s_held & ~was; was = s_held;
            if (go) { if ((dark += .05f) >= 1.15f) break; continue; }
            if (dark > 0) dark -= .06f;
            if (hit & (M_LEFT | M_RIGHT)) { now = (now + (hit & M_RIGHT ? 1 : int(all.size()) - 1)) % int(all.size()); note = ""; }
            if ((hit & M_NEXT) && songs(all) > 1) {
                int k = s_song; const int n = int(all.size()); do k = (k + 1) % n; while (k != s_song && (!all[size_t(k)].here || all[size_t(k)].song.empty()));
                if (k != s_song) { s_song = k; song_start(songOf(all[size_t(k)]).c_str()); if (FILE* f = fopen(SONG_AT, "w")) { fprintf(f, "%d\n", k); fclose(f); } note = ""; }
                else for (const Version& v : all) if (!v.here && !v.tune.empty()) { static std::string say; say = v.tune + " comes with " + v.name + "."; note = say.c_str(); }
            }
            if ((hit & M_MORE) && online(all[size_t(now)])) { if (FILE* f = fopen(PS3_USRDIR "/data/account.txt", "w")) fclose(f); go = true; }  // its own program asks (ps3_main.cpp)
            if (hit & M_OK) { if (all[size_t(now)].here) go = true; else if (all[size_t(now)].get) { if (FILE* f = fopen(PS3_USRDIR "/data/fetch.txt", "w")) { fprintf(f, "%d\n", now); fclose(f); } go = true; } else { static std::string say; say = all[size_t(now)].name + " is not installed. Put its files on a USB drive, plug it in and start again."; note = say.c_str(); } }
            at += (float(now) - at) * .25f;
        }
        song_stop(); s_front.store(0, std::memory_order_release); s_choosing = false; usleep(50000); s_newest.store(-1);
        if (FILE* f = fopen(CHOSEN_AT, "w")) { fprintf(f, "%d\n", now); fclose(f); }
    } else now = test;
    ps3_log("[ps3] version %d\n", now);
    if (!all[size_t(now)].program.empty() && (all[size_t(now)].here || all[size_t(now)].get)) {
        const std::string p = PS3_USRDIR "/" + all[size_t(now)].program; fflush(stderr); ps3_sound_quiet();
        s_front.store(2, std::memory_order_release); for (int i = 0; i < 300 && s_front.load() != 3; i++) usleep(10000);
        sysProcessExitSpawn2(p.c_str(), nullptr, nullptr, nullptr, 0, 1001, SYS_PROCESS_SPAWN_STACK_SIZE_1M);
        ps3_quit("the other program does not start");
    }
}
