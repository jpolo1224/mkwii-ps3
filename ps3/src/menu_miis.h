// The page of the settings where Miis are made, changed, taken from a USB drive and thrown away. Part of menu.cpp.
constexpr uint32_t SMALL_AT = 0x9C440000u, BIG_AT = 0x9C540000u;  // sixteen of 128 x 128 in one picture, then two of 256 x 256 in turn
enum { MII_SMALL = 128, MII_BIG = 256, MII_ACROSS = 6, MII_ROWS = 2, MII_CELLS = MII_ACROSS * MII_ROWS };
enum { ROW_NAME = 200, ROW_SAVE, ROW_DELETE, ROW_RANDOM };
struct MiiPart { const char* name; short rows[9]; };
const MiiPart MII_PARTS[] = {
    {"Mii", {ROW_NAME, MI_GIRL, MI_COLOR, MI_HEIGHT, MI_WEIGHT, ROW_RANDOM, ROW_SAVE, ROW_DELETE, -1}},
    {"Head", {MI_FACE, MI_SKIN, MI_FEATURE, MI_HAIR, MI_HAIR_COLOR, MI_HAIR_PART, -1}},
    {"Brows", {MI_BROW, MI_BROW_COLOR, MI_BROW_SIZE, MI_BROW_TURN, MI_BROW_Y, MI_BROW_X, -1}},
    {"Eyes", {MI_EYE, MI_EYE_COLOR, MI_EYE_SIZE, MI_EYE_TURN, MI_EYE_Y, MI_EYE_X, -1}},
    {"Nose", {MI_NOSE, MI_NOSE_SIZE, MI_NOSE_Y, MI_LIP, MI_LIP_COLOR, MI_LIP_SIZE, MI_LIP_Y, -1}},
    {"Extras", {MI_GLASSES, MI_GLASSES_COLOR, MI_GLASSES_SIZE, MI_GLASSES_Y, MI_MOLE, MI_MOLE_SIZE, MI_MOLE_Y, MI_MOLE_X, -1}},
    {"Beard", {MI_MUSTACHE, MI_BEARD, MI_BEARD_COLOR, MI_MUSTACHE_SIZE, MI_MUSTACHE_Y, -1}}};
constexpr int MII_PARTS_COUNT = sizeof MII_PARTS / sizeof *MII_PARTS;
const char* miiRow(int id) {
    switch (id) {
        case ROW_NAME: return "Name"; case ROW_SAVE: return "Save"; case ROW_DELETE: return "Delete this Mii"; case ROW_RANDOM: return "Surprise me";
        case MI_GIRL: return "Kind"; case MI_COLOR: return "Favorite color"; case MI_HEIGHT: return "Height"; case MI_WEIGHT: return "Weight";
        case MI_FACE: return "Shape"; case MI_SKIN: return "Skin"; case MI_FEATURE: return "Make-up and lines"; case MI_HAIR: return "Hair"; case MI_HAIR_COLOR: return "Hair color"; case MI_HAIR_PART: return "Hair parting";
        case MI_NOSE: return "Nose"; case MI_NOSE_SIZE: return "Nose size"; case MI_NOSE_Y: return "Nose height"; case MI_LIP: return "Mouth"; case MI_LIP_COLOR: return "Mouth color"; case MI_LIP_SIZE: return "Mouth size"; case MI_LIP_Y: return "Mouth height";
        case MI_GLASSES: return "Glasses"; case MI_GLASSES_COLOR: return "Glasses color"; case MI_GLASSES_SIZE: return "Glasses size"; case MI_GLASSES_Y: return "Glasses height"; case MI_MOLE: return "Mole"; case MI_MOLE_SIZE: return "Mole size"; case MI_MOLE_Y: return "Mole height"; case MI_MOLE_X: return "Mole, left to right";
        case MI_MUSTACHE: return "Mustache"; case MI_BEARD: return "Beard"; case MI_BEARD_COLOR: return "Color"; case MI_MUSTACHE_SIZE: return "Mustache size"; case MI_MUSTACHE_Y: return "Mustache height";
        case MI_BROW: case MI_EYE: return "Shape"; case MI_BROW_COLOR: case MI_EYE_COLOR: return "Color"; case MI_BROW_SIZE: case MI_EYE_SIZE: return "Size"; case MI_BROW_TURN: case MI_EYE_TURN: return "Turn"; case MI_BROW_Y: case MI_EYE_Y: return "Height"; case MI_BROW_X: case MI_EYE_X: return "Distance";
    }
    return "";
}
// What grows downwards or the other way than its name says is turned around
bool miiDown(int id) { return id == MI_NOSE_Y || id == MI_LIP_Y || id == MI_GLASSES_Y || id == MI_MOLE_Y || id == MI_MUSTACHE_Y || id == MI_BROW_Y || id == MI_EYE_Y; }
int miiLow(int id) { return id == MI_BROW_Y ? 3 : 0; }
bool miiSlides(int id) { return id == MI_HEIGHT || id == MI_WEIGHT || miiDown(id) || id == MI_BROW_X || id == MI_EYE_X || id == MI_MOLE_X || miiRow(id)[0] == 'T' || strstr(miiRow(id), "ize"); }
const char* const MII_COLORS[] = {"Red", "Orange", "Yellow", "Light green", "Green", "Blue", "Light blue", "Pink", "Purple", "Brown", "White", "Black"};
const char KEYS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .-_!?&+"; constexpr int KEY_ACROSS = 10, KEY_COUNT = sizeof KEYS - 1;

int s_miiMode, s_miiAt, s_miiPart, s_miiRow, s_miiKey, s_miiSlot = -1, s_bigNow; bool s_miiSure, s_miiOpen, s_miiAnew; float s_miiTurn; Mii s_mii; std::string s_miiSays;  // mode 0: all of them, 1: one is changed, 2: its name
struct Shown { bool there; Mii m; } s_small[MII_CELLS]; std::vector<int> s_slots;
// Four bytes a dot, in tiles of 4 x 4: first alpha and red, then green and blue
void miiPicture(uint32_t at, uint32_t across, uint32_t x0, uint32_t y0, uint32_t side, const Mii& m, float turn) {
    static uint8_t dots[MII_BIG * MII_BIG * 4]; mii_draw(m, int(side), turn, dots); uint8_t* const to = ram(at);
    for (uint32_t y = 0; y < side; y++) for (uint32_t x = 0; x < side; x++) { const uint8_t* const q = dots + 4 * (y * side + x); const uint32_t a = x0 + x, b = y0 + y; uint8_t* const t = to + (b / 4 * (across / 4) + a / 4) * 64 + (b % 4 * 4 + a % 4) * 2; t[0] = q[3]; t[1] = q[0]; t[32] = q[1]; t[33] = q[2]; }
    dirty_mark(at, across * (y0 + side) * 4);
}
void miiCount() { s_slots.clear(); const std::vector<uint8_t>& f = miis_all(); for (size_t i = 0; i < MIIS; i++) if (mii_there(mii_at(f, i))) s_slots.push_back(int(i)); }
uint32_t miiDice() { static uint32_t v = 0; if (!v) v = uint32_t(ticks()) | 1; v ^= v << 13; v ^= v >> 17; v ^= v << 5; return v >> 3; }
void miiSurprise(Mii& m) {
    const auto any = [&](int f) { mii_set(m, f, int(miiDice() % uint32_t(MII_FIELD[f].most + 1))); }; const auto near = [&](int f, int from, int to) { mii_set(m, f, from + int(miiDice() % uint32_t(to - from + 1))); }; const auto rare = [&](int f, uint32_t of) { if (miiDice() % of) mii_set(m, f, 0); else any(f); };
    for (int f : {MI_GIRL, MI_COLOR, MI_FACE, MI_SKIN, MI_HAIR, MI_HAIR_COLOR, MI_HAIR_PART, MI_BROW, MI_EYE, MI_EYE_COLOR, MI_NOSE, MI_LIP, MI_LIP_COLOR, MI_GLASSES_COLOR}) any(f);
    mii_set(m, MI_BROW_COLOR, mii_get(m, MI_HAIR_COLOR)); mii_set(m, MI_BEARD_COLOR, mii_get(m, MI_HAIR_COLOR)); near(MI_HEIGHT, 20, 110); near(MI_WEIGHT, 20, 110);
    near(MI_BROW_TURN, 5, 7); near(MI_BROW_SIZE, 3, 5); near(MI_BROW_Y, 8, 11); near(MI_BROW_X, 2, 3); near(MI_EYE_TURN, 3, 5); near(MI_EYE_SIZE, 3, 5); near(MI_EYE_Y, 11, 13); near(MI_EYE_X, 2, 3);
    near(MI_NOSE_SIZE, 3, 5); near(MI_NOSE_Y, 8, 10); near(MI_LIP_SIZE, 3, 5); near(MI_LIP_Y, 12, 14); rare(MI_FEATURE, 6); rare(MI_GLASSES, 5); mii_set(m, MI_GLASSES_SIZE, 4); mii_set(m, MI_GLASSES_Y, 10);
    rare(MI_MUSTACHE, mii_get(m, MI_GIRL) ? 1000 : 7); rare(MI_BEARD, mii_get(m, MI_GIRL) ? 1000 : 7); mii_set(m, MI_MUSTACHE_SIZE, 4); mii_set(m, MI_MUSTACHE_Y, 10); rare(MI_MOLE, 8);
}
void miiChanged() { s_miiAnew = true; }
void miiEdit(int slot) {
    s_miiSlot = slot; s_miiMode = 1; s_miiPart = s_miiRow = 0; s_miiSure = false; s_miiSays.clear(); miiChanged();
    if (slot >= 0) { s_mii = mii_at(miis_all(), size_t(slot)); return; }
    uint8_t mac[6]; for (uint8_t& b : mac) b = uint8_t(miiDice()); s_mii = mii_new(uint32_t(time(nullptr)) - 1136073600u + miiDice() % 4096 * 4, mac); miiSurprise(s_mii);
}
bool miiInput(unsigned hit) {  // false: the menu itself takes what was pressed
    if (!s_miiOpen) { s_miiOpen = true; s_miiMode = 0; s_miiAt = 0; s_miiSays.clear(); miiCount(); for (Shown& s : s_small) s.there = false; if (!mii_draw_start(PS3_USRDIR "/disc/files/contents/RFLRes01.arc")) s_miiSays = "The Miis' faces are missing from the disc's files."; }
    if (s_miiMode == 0) {  // the first two are "New" and "From USB"
        const int n = int(s_slots.size()) + 2; if (hit & (M_PREV | M_NEXT | M_BACK)) return false;
        if (hit & M_LEFT) s_miiAt = (s_miiAt + n - 1) % n; if (hit & M_RIGHT) s_miiAt = (s_miiAt + 1) % n;
        if (hit & M_UP && s_miiAt >= MII_ACROSS) s_miiAt -= MII_ACROSS; if (hit & M_DOWN) { if (s_miiAt + MII_ACROSS < n) s_miiAt += MII_ACROSS; else if (s_miiAt / MII_ACROSS < (n - 1) / MII_ACROSS) s_miiAt = n - 1; }
        if (hit & 15) s_miiSays.clear();
        if (hit & M_OK) {
            if (s_miiAt == 0) { if (s_slots.size() >= MIIS) s_miiSays = "There is no room: 100 Miis are the most."; else miiEdit(-1); }
            else if (s_miiAt == 1) { char says[96]; miis_fetch(says, sizeof says); s_miiSays = says; miiCount(); }
            else miiEdit(s_slots[size_t(s_miiAt - 2)]);
        }
        return true;
    }
    if (s_miiMode == 2) {
        std::string name = mii_name(s_mii); const int lines = (KEY_COUNT + KEY_ACROSS - 1) / KEY_ACROSS;
        if (hit & M_LEFT) s_miiKey = (s_miiKey + KEY_COUNT - 1) % KEY_COUNT; if (hit & M_RIGHT) s_miiKey = (s_miiKey + 1) % KEY_COUNT;
        if (hit & M_UP) s_miiKey = (s_miiKey + (lines - 1) * KEY_ACROSS) % (lines * KEY_ACROSS); if (hit & M_DOWN) s_miiKey = (s_miiKey + KEY_ACROSS) % (lines * KEY_ACROSS); if (s_miiKey >= KEY_COUNT) s_miiKey = KEY_COUNT - 1;
        if (hit & M_OK && name.size() < 10) { name += KEYS[s_miiKey]; mii_rename(s_mii, name.c_str()); }
        if (hit & M_BACK) { if (name.empty()) s_miiMode = 1; else { name.erase(name.size() - 1); mii_rename(s_mii, name.c_str()); } }
        if (hit & M_MORE) { while (!name.empty() && name[name.size() - 1] == ' ') name.erase(name.size() - 1); if (name.empty()) name = "Mii"; mii_rename(s_mii, name.c_str()); s_miiMode = 1; }
        return true;
    }
    if (hit & (M_PREV | M_NEXT)) { s_miiPart = (s_miiPart + (hit & M_NEXT ? 1 : MII_PARTS_COUNT - 1)) % MII_PARTS_COUNT; s_miiRow = 0; s_miiSure = false; return true; }
    int n = 0; while (MII_PARTS[s_miiPart].rows[n] >= 0) n++;
    if (hit & M_UP) s_miiRow = (s_miiRow + n - 1) % n; if (hit & M_DOWN) s_miiRow = (s_miiRow + 1) % n; const int id = MII_PARTS[s_miiPart].rows[s_miiRow]; if (hit & (M_UP | M_DOWN)) s_miiSure = false;
    if (hit & M_BACK) { s_miiMode = 0; s_miiSays = "Nothing was changed."; return true; }
    if (hit & M_MORE) { s_miiTurn = s_miiTurn == 0 ? .7f : s_miiTurn > 0 ? -.7f : 0; miiChanged(); }
    if (id < MI_COUNT) {
        const int low = miiLow(id), most = MII_FIELD[id].most, step = id == MI_HEIGHT || id == MI_WEIGHT ? 4 : 1; int v = mii_get(s_mii, id), by = hit & (M_RIGHT | M_OK) ? step : hit & M_LEFT ? -step : 0; if (!by) return true;
        if (miiDown(id)) by = -by; v += by; if (miiSlides(id)) v = v < low ? low : v > most ? most : v; else v = v < low ? most : v > most ? low : v; mii_set(s_mii, id, v); miiChanged();
    } else if (hit & M_OK) {
        if (id == ROW_NAME) { s_miiMode = 2; s_miiKey = 0; } else if (id == ROW_RANDOM) { miiSurprise(s_mii); miiChanged(); }
        else {
            std::vector<uint8_t>& f = miis_all(); const int slot = s_miiSlot;
            if (id == ROW_DELETE) { if (!s_miiSure && slot >= 0) { s_miiSure = true; return true; } if (slot >= 0) { Mii none; std::memset(none.b, 0, MII); mii_put(f, size_t(slot), none); } }
            else if (slot >= 0) mii_put(f, size_t(slot), s_mii); else mii_add(f, s_mii);
            s_miiSays = !miis_keep() ? "It could not be written: is the hard disk full?" : id == ROW_SAVE ? mii_name(s_mii) + " is saved." : "It is gone."; s_miiMode = 0; miiCount(); const int all = int(s_slots.size()) + 2; if (slot < 0) s_miiAt = all - 1; if (s_miiAt >= all) s_miiAt = all - 1;
        }
    }
    return true;
}
void miiPaint(uint32_t WHITE, uint32_t DARK, uint32_t BLUE, uint32_t YELLOW, uint32_t SHADE) {
    const auto chosen = [&](float x, float y, float w, float h) { round(x + 2, y + 3, w, h, h < 60 ? h / 2 : 20, SHADE, SHADE); round(x, y, w, h, h < 60 ? h / 2 : 20, 0x6FE6FFFFu, 0x3C78E0FFu); round(x + 4, y + 4, w - 8, h - 8, h < 60 ? h / 2 - 4 : 16, WHITE, 0xA9C4F2FFu); };
    if (s_miiMode == 0) {
        const int from = s_miiAt / MII_ACROSS > 0 ? (s_miiAt / MII_ACROSS - (s_miiAt / MII_ACROSS == (int(s_slots.size()) + 1) / MII_ACROSS && s_miiAt / MII_ACROSS > 0 ? 1 : 0)) * MII_ACROSS : 0, n = int(s_slots.size()) + 2; bool drawn = false;
        for (int i = 0; i < MII_CELLS && from + i < n; i++) {
            const int k = from + i; const float w = 150, h = 196, x = 172 + float(i % MII_ACROSS) * 157, y = 168 + float(i / MII_ACROSS) * 204; const bool on = k == s_miiAt; const uint32_t c = on ? DARK : WHITE;
            if (on) chosen(x, y, w, h); else round(x, y, w, h, 20, 0x00000028u, 0x00000028u);
            if (k < 2) { const char* const a = k ? "From USB" : "New Mii"; text(x + w / 2 - wide(a, 25) / 2, y + 152, 25, a, c); const char* const s = k ? "USB" : "+"; const float z = k ? 44.0f : 92.0f; text(x + w / 2 - wide(s, z) / 2, y + (k ? 58.0f : 26.0f), z, s, on ? BLUE : WHITE); continue; }
            const Mii m = mii_at(miis_all(), size_t(s_slots[size_t(k - 2)])); const int q = k % MII_CELLS; Shown& s = s_small[q]; const uint32_t u = uint32_t(q % 4) * MII_SMALL, v = uint32_t(q / 4) * MII_SMALL;
            if (!s.there || std::memcmp(s.m.b, m.b, MII)) { if (drawn) continue; drawn = true; s.m = m; s.there = true; miiPicture(SMALL_AT, 512, u, v, MII_SMALL, m, 0); }  // one each time: it takes a while
            put(MIIS_SMALL, x + 8, y + 10, 134, 134, float(u), float(v), MII_SMALL, MII_SMALL, 0xFFFFFFFFu, 0xFFFFFFFFu);
            const std::string name = mii_name(m); float size = 24; while (size > 12 && wide(name.c_str(), size) > w - 12) size -= 1; text(x + w / 2 - wide(name.c_str(), size) / 2, y + 154, size, name.c_str(), c);
        }
        char all[40]; snprintf(all, sizeof all, "%d of %d", int(s_slots.size()), int(MIIS)); text(1108 - wide(all, 21), 576, 21, all, WHITE); if (!s_miiSays.empty()) text(196, 576, 23, s_miiSays.c_str(), YELLOW);
        return;
    }
    if (s_miiAnew) { s_miiAnew = false; s_bigNow ^= 1; miiPicture(BIG_AT + uint32_t(s_bigNow) * MII_BIG * MII_BIG * 4, MII_BIG, 0, 0, MII_BIG, s_mii, s_miiTurn); }
    round(172, 168, 330, 430, 24, 0xF4FBFFFFu, 0xBFDDF4FFu); put(uint32_t(MIIS_BIG + s_bigNow), 182, 186, 310, 310, 0, 0, MII_BIG, MII_BIG, 0xFFFFFFFFu, 0xFFFFFFFFu);
    std::string name = mii_name(s_mii); if (s_miiMode == 2 && ticks() / (TICKS / 3) % 2) name += "_"; float size = 36; while (size > 16 && wide(name.c_str(), size) > 310) size -= 1; text(337 - wide(name.c_str(), size) / 2, 520, size, name.c_str(), DARK);
    if (s_miiMode == 2) {
        text(540, 172, 27, "Name", WHITE); char left[32]; snprintf(left, sizeof left, "%d of 10 letters", int(mii_name(s_mii).size())); text(1100 - wide(left, 22), 174, 22, left, WHITE);
        for (int i = 0; i < KEY_COUNT; i++) { const float x = 534 + float(i % KEY_ACROSS) * 57, y = 216 + float(i / KEY_ACROSS) * 51; const bool on = i == s_miiKey; const char s[2] = {KEYS[i], 0}; if (on) chosen(x, y, 53, 47); else round(x, y, 53, 47, 14, 0x00000028u, 0x00000028u); if (KEYS[i] == ' ') box(x + 14, y + 32, 25, 4, on ? DARK : WHITE); else text(x + 26 - wide(s, 29) / 2, y + 7, 29, s, on ? DARK : WHITE); }
        return;
    }
    float x = 540; for (int i = 0; i < MII_PARTS_COUNT; i++) { const float w = wide(MII_PARTS[i].name, 22) + 24; if (i == s_miiPart) round(x, 168, w, 34, 17, WHITE, 0xBFE4FFFFu); text(x + 12, 171, 22, MII_PARTS[i].name, i == s_miiPart ? DARK : WHITE); x += w + 2; }
    float y = 216; for (int i = 0; MII_PARTS[s_miiPart].rows[i] >= 0; i++, y += 47) {
        const int id = MII_PARTS[s_miiPart].rows[i]; const bool on = i == s_miiRow; const uint32_t c = on ? DARK : WHITE; if (on) chosen(526, y, 586, 45); text(550, y + 8, 25, id == ROW_DELETE && s_miiSlot < 0 ? "Throw it away" : id == ROW_DELETE && s_miiSure ? "Cross again: delete it" : miiRow(id), c);
        if (id >= MI_COUNT) { if (id == ROW_NAME) { const std::string s = mii_name(s_mii); text(1088 - wide(s.c_str(), 25), y + 8, 25, s.c_str(), c); } continue; }
        const int v = mii_get(s_mii, id), low = miiLow(id), most = MII_FIELD[id].most; char s[32];
        if (miiSlides(id)) { float part = float(v - low) / float(most - low); if (miiDown(id)) part = 1 - part; const float my = y + 22; round(840, my - 5, 240, 10, 5, on ? 0x8FA6C8FFu : 0x1F6F78FFu, on ? 0x8FA6C8FFu : 0x1F6F78FFu); if (part > .05f) round(840, my - 5, 240 * part, 10, 5, YELLOW, 0xFFB52AFFu); round(840 + 240 * part - 11, my - 11, 22, 22, 11, BLUE, BLUE); round(840 + 240 * part - 8, my - 8, 16, 16, 8, WHITE, 0xD8E8FFFFu); continue; }
        if (id == MI_GIRL) snprintf(s, sizeof s, "%s", v ? "Girl" : "Boy"); else if (id == MI_COLOR) snprintf(s, sizeof s, "%s", MII_COLORS[v]); else if (id == MI_HAIR_PART || id == MI_MOLE) snprintf(s, sizeof s, "%s", id == MI_MOLE ? v ? "On" : "Off" : v ? "Right" : "Left");
        else if ((id == MI_GLASSES || id == MI_MUSTACHE || id == MI_BEARD || id == MI_FEATURE) && !v) snprintf(s, sizeof s, "None"); else snprintf(s, sizeof s, "%d of %d", v + (id == MI_GLASSES || id == MI_MUSTACHE || id == MI_BEARD || id == MI_FEATURE ? 0 : 1), most + (id == MI_GLASSES || id == MI_MUSTACHE || id == MI_BEARD || id == MI_FEATURE ? 0 : 1));
        const float w = wide(s, 25); text(1062 - w, y + 8, 25, s, c); if (on) { text(1062 - w - 26, y + 8, 25, "<", BLUE); text(1070, y + 8, 25, ">", BLUE); }
    }
}
const char* miiKeys() { return s_miiMode == 0 ? "Cross: choose    Circle: close    L1 / R1: page" : s_miiMode == 1 ? "Left / Right: change    L1 / R1: part    Triangle: turn    Circle: leave it as it was" : "Cross: type    Circle: erase    Triangle: done"; }
