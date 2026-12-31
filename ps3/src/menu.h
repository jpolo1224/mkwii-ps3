// The port's own settings (Select + Start) and the menu they are in. Closed, it costs nothing.
#pragma once
#include <cstdint>
#include <vector>
enum Set { S_VOLUME, S_CROSS, S_CIRCLE, S_SQUARE, S_TRIANGLE, S_L1, S_R1, S_L2, S_R2, S_DEAD, S_RUMBLE, S_RUMBLE_SIZE, S_MOVE, S_STUFF, S_FOUR, S_COUNT };
enum Act { ACT_NONE, ACT_A, ACT_B, ACT_X, ACT_Y, ACT_Z, ACT_L, ACT_R, ACT_WALK };  // a GameCube controller's buttons, and one that makes the D-pad push the stick only half way
extern int set[S_COUNT];
void settings_load();
int settings_language();  // as the game's console counts them: 1 is English, all this disc has
enum { M_UP = 1, M_DOWN = 2, M_LEFT = 4, M_RIGHT = 8, M_OK = 16, M_BACK = 32, M_PREV = 64, M_NEXT = 128, M_OPEN = 256, M_MORE = 512 };
extern bool menu_open;
extern volatile bool menu_asking;   // a window of the system's has a question: the game hears of nobody
bool menu_ask_account(const char* question);            // puts it up; the answer comes later
bool menu_account_wanted();          // it was yes
void menu_input(unsigned held);  // once a refresh, by the thread that reads the controller; it also draws the menu up
void menu_play();                // by the graphics thread, before a finished picture is copied out

// The start: which version to play (import.h). menu_choose returns when the game itself was chosen, and starts the other programs.
struct Version;
void menu_choose(const std::vector<Version>& all);  // by the thread that starts the game, after gx::start()
bool menu_front();    // by the graphics thread, before the game's commands: draws one picture, or says there is nothing to choose
void menu_note(const char* text, uint32_t ms, uint32_t color);  // a short message in the corner, from any thread; color: 0xRRGGBBAA
