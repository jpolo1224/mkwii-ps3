/* Where the game's pictures show buttons: marks of a few bytes of each, and places; nothing of the pictures. Here they are the
 * first four sheets of the font with the signs, in the game's own and in Retro Rewind's, which has more signs behind them.
 * Which button, how, x, y, width, height */
static const PadPlace k_places[] = {
    {WII_TWO, 1, 50, 9, 33, 33},
    {WII_TWO, 1, 97, 12, 27, 27},
    {WII_A, 1, 139, 10, 32, 32},
    {WII_A, 1, 185, 12, 27, 27},
    {WII_A, 1, 6, 9, 32, 32},
    {WII_A, 1, 53, 12, 27, 27},
    {WII_A, 1, 95, 10, 32, 32},
    {WII_A, 1, 141, 12, 27, 27},
    {WII_B, 0, 184, 6, 29, 41},
    {WII_ONE, 1, 7, 9, 32, 32},
    {WII_PLUS, 1, 51, 11, 32, 32},
    {WII_PLUS, 1, 98, 15, 26, 26},
    {WII_B, 1, 138, 9, 32, 32},
    {WII_B, 1, 182, 10, 33, 33},
    {WII_PLUS, 1, 7, 11, 32, 32},
    {WII_PLUS, 1, 53, 13, 28, 28},
};
static const PadSheet k_sheets[] = {   /* mark, format, width, height, first place, how many */
    {0x5CAD2A83u, 5, 256, 64, 0, 4},
    {0x273D0A3Du, 5, 256, 64, 4, 5},
    {0x44664552u, 5, 256, 64, 9, 5},
    {0xB2151F43u, 5, 256, 64, 14, 2},
    {0x83D9FEF1u, 5, 256, 64, 0, 4},
    {0xC32789BFu, 5, 256, 64, 4, 5},
    {0xE133E716u, 5, 256, 64, 9, 5},
    {0xEDB23D2Bu, 5, 256, 64, 14, 2},
};
