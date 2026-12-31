// Between the game and the part that plays over the network, which is made on its own: the online service's own code and what
// it stands on here. Plain numbers only, since neither side knows the other's headers. That part may be missing: weak.
#pragma once
#include <cstdint>
#define ONLINE_MAY __attribute__((weak))

// ---- what the game asks it (all from the game's thread). `gpr`: the game's 32 registers, which it may change; `all`: the
// whole of the processor's state, `size` bytes, to keep and to put back
struct OnlineState { uint32_t* gpr; uint32_t* lr; void* all; uint32_t size; };
enum OnlineNext { ONLINE_FRAME, ONLINE_SKIP, ONLINE_CALL };      // go on; not this time; call `target`, then ask again
void online_account(const char* folder, bool open) ONLINE_MAY;    // before the game: who is playing; `open`: the player asked for it
bool online_start(const char* folder) ONLINE_MAY;
bool online_connected() ONLINE_MAY;
// A file from the internet from a place in it on, handed over piece by piece (`all`: its size, 0 unknown) until `got` says no.
// `proofs`: whom to believe. 0: it ended, or was told to; else what went wrong
int online_fetch(const char* url, const char* proofs, uint64_t from, bool (*got)(void* with, const uint8_t* p, uint32_t n, uint64_t all), void* with) ONLINE_MAY;
int online_top(const OnlineState& s, uint32_t* target) ONLINE_MAY;
void online_frame_end(const OnlineState& s) ONLINE_MAY;
void online_loop_end(const OnlineState& s) ONLINE_MAY;
bool online_drives() ONLINE_MAY;                                 // one step of the game for each turn of the loop
void online_match_made(const OnlineState& s) ONLINE_MAY;
void online_stage_file(const OnlineState& s) ONLINE_MAY;
void online_pads_read(const OnlineState& s) ONLINE_MAY;
void online_pads_done(const OnlineState& s) ONLINE_MAY;
void online_pad(int channel, uint8_t record[12]) ONLINE_MAY;     // the record of a controller, as the game is about to get it
int online_motor(int channel) ONLINE_MAY;                        // whose controller shakes, -1: nobody's
void online_stop() ONLINE_MAY;
const char* online_where(int* players, int* most) ONLINE_MAY;      // the match or the room the player is in, nothing: neither; about once a second

bool online_on();                                                // it is there and has started: the pads are read before that

// ---- what it asks us
uint8_t* online_ram(uint32_t address, uint32_t size);            // nothing when not all of it is memory
uint64_t online_ticks();                                         // the game's clock
extern const uint32_t ONLINE_TICKS;                              // of it, in a second
void online_say(const char* text);                               // for the log
void online_message(const char* text, uint32_t ms, uint32_t colour);
void online_local_pad(int channel, uint8_t record[12]);
void online_quit(const char* why);
void online_need_account(const char* question);                                 // the player chose to play online, and nobody is signed in
// Before the game, over its own picture (import.cpp)
bool online_ask(const char* text, bool question);                // yes; or read
bool online_type(const char* title, char* text, uint32_t size, bool secret);  // changes `text`; false: they went back
void online_wait(const char* text, void (*work)(void*), void* with);  // `work` on a thread of its own, till it is done
