// c++ -std=c++20 -o /tmp/seats tools/seats_test.cpp && /tmp/seats
#include "../ps3/src/seats.h"
#include <cstdio>
#include <initializer_list>
static int bad;
struct T { Seat s[4]; bool on[7] = {}; void step(std::initializer_list<int> press = {}) { bool b[7] = {}; for (int p : press) b[p] = true; seat_players(s, 4, on, b, 7); }
    void want(const char* what, int a, int b, int c = -1, int d = -1) { const int w[4] = {a, b, c, d}; bool ok = true; for (int i = 0; i < 4; i++) ok &= (s[i].here ? s[i].port : -1) == w[i]; if (!ok) bad++;
        printf("%s %s (%d %d %d %d)\n", ok ? "ok  " : "FAIL", what, s[0].here ? s[0].port : -1, s[1].here ? s[1].port : -1, s[2].here ? s[2].port : -1, s[3].here ? s[3].port : -1); } };
int main() {
    { T t; t.on[0] = true; t.step(); t.want("one, nothing pressed", -1, -1); t.step({0}); t.want("one, pressed", 0, -1); t.step({0}); t.want("held", 0, -1); }
    { T t; t.on[0] = t.on[1] = true; t.step(); t.step({1}); t.want("an idle one first, the player on the second", 1, -1); for (int i = 0; i < 100; i++) t.step(); t.want("and it stays so", 1, -1); }
    { T t; t.on[2] = t.on[5] = true; t.step({5}); t.step({2}); t.want("two players in the order of their presses", 5, 2); t.on[5] = false; t.step(); t.want("the first one's drops out", -1, 2); t.step({2}); t.want("the other's presses change nothing", -1, 2); t.on[5] = true; t.step(); t.want("it is back, without a press", 5, 2); }
    { T t; t.on[0] = true; t.step({0}); t.on[0] = false; t.step(); t.on[3] = true; t.step(); t.want("lost, another one is there", -1, -1); t.step({3}); t.want("goes on with that one", 3, -1); t.on[0] = true; t.step(); t.want("the old one is back, unused", 3, -1); t.step({0}); t.want("and becomes the second", 3, 0); }
    { T t; for (int i = 0; i < 6; i++) t.on[i] = true; t.step({0, 1, 2, 3, 4, 5}); t.want("six at once", 0, 1, 2, 3); }
    printf(bad ? "%d FAILED\n" : "all right\n", bad); return bad;
}
