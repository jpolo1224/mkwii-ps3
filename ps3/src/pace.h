#pragma once
#include <cstdint>
int pace_way();
uint32_t pace_fields();   // how many refreshes the game wants a picture to last
void pace_report();       // what the game made since the last one
extern unsigned g_pace_slower;   // for trying out: so many tenths of a ms longer for the game to make a picture
