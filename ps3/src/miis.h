// The Miis, where a Wii keeps them: /shared2/menu/FaceLib/RFL_DB.dat holds a hundred of 74 bytes
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
constexpr size_t MII = 74, MIIS = 100, MII_FILE = 0x1F1E0;
struct Mii { uint8_t b[MII]; };
// What makes one up, in the order the bits lie in; the numbers are the game's own, not those a menu shows
enum { MI_GIRL, MI_MONTH, MI_DAY, MI_COLOR, MI_FAVORITE, MI_HEIGHT, MI_WEIGHT, MI_FACE, MI_SKIN, MI_FEATURE, MI_NOMINGLE, MI_HAIR, MI_HAIR_COLOR, MI_HAIR_PART,
    MI_BROW, MI_BROW_TURN, MI_BROW_COLOR, MI_BROW_SIZE, MI_BROW_Y, MI_BROW_X, MI_EYE, MI_EYE_TURN, MI_EYE_Y, MI_EYE_COLOR, MI_EYE_SIZE, MI_EYE_X,
    MI_NOSE, MI_NOSE_SIZE, MI_NOSE_Y, MI_LIP, MI_LIP_COLOR, MI_LIP_SIZE, MI_LIP_Y, MI_GLASSES, MI_GLASSES_COLOR, MI_GLASSES_SIZE, MI_GLASSES_Y,
    MI_MUSTACHE, MI_BEARD, MI_BEARD_COLOR, MI_MUSTACHE_SIZE, MI_MUSTACHE_Y, MI_MOLE, MI_MOLE_SIZE, MI_MOLE_Y, MI_MOLE_X, MI_COUNT };
struct MiiField { uint8_t at, bytes, shift, bits, most; };  // the big-endian number at that byte, how far its lowest bit is up, and the highest value the game takes
extern const MiiField MII_FIELD[MI_COUNT];
int mii_get(const Mii& m, int field);
void mii_set(Mii& m, int field, int v);
bool mii_ok(const Mii& m);                       // the game would take it
bool mii_there(const Mii& m);                    // the place is not empty
std::string mii_name(const Mii& m);              // what is not ASCII becomes '?'
void mii_rename(Mii& m, const char* name);       // 10 letters
Mii mii_new(uint32_t seconds, const uint8_t mac[6]);  // a plain one with a number of its own

uint16_t mii_sum(const uint8_t* p, size_t n);
std::vector<uint8_t> mii_empty_file();
bool mii_file_ok(const std::vector<uint8_t>& f);
void mii_seal(std::vector<uint8_t>& f);          // its check sum
Mii mii_at(const std::vector<uint8_t>& f, size_t i);
void mii_put(std::vector<uint8_t>& f, size_t i, const Mii& m);
int mii_add(std::vector<uint8_t>& f, const Mii& m);  // where it went, -1: full, -2: it is there already

// Its head as a picture (mii_draw.cpp)
bool mii_draw_start(const char* arc);            // files/contents/RFLRes01.arc
void mii_draw_end();                             // the room it took is free again
void mii_draw(const Mii& m, int side, float turn, uint8_t* rgba);  // side x side dots of four bytes

// On the console
void miis_start();                               // before the game: the file is there, and what lay in USRDIR/miis is in it
int miis_fetch(char* says, size_t n);            // from a USB drive, now; how many are new
std::vector<uint8_t>& miis_all();                // the file
bool miis_keep();                                // written, and handed to the game that runs
