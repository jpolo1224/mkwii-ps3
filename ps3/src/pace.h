#pragma once
#include <cstdint>
int pace_way();
uint32_t pace_fields();   // how many refreshes the game wants a picture to last
void pace_counts(uint32_t* begun, uint32_t* late);
extern unsigned g_pace_slower;   // for trying out: so many tenths of a ms longer for the game to make a picture
