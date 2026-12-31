// Loads that meet the same addresses in the same order in every picture, as lists do whose things lie all over the memory: each
// writes down what it was given, and asks for what came so many visits later in the last picture (tools/chain.cpp finds them in
// recorded races). The lists begin again when the game begins to draw a picture (chains_begin, ps3/src/fast.cpp).
#pragma once
#include <cstdint>
namespace game { struct Chain { uint32_t at; int by; };
constexpr Chain CHAINS[] = {
    {0, 0},
};
constexpr int CHAIN_MOST = 128; constexpr uint32_t CHAIN_BYTES = 4096;     // so many addresses in one; bit 12 of a place in it is always 0
}
