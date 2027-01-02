// Which controller is whose. A controller that is there is nobody's until a button of it is pressed, so one that lies about, or
// something that only claims to be one, takes no player away. Who lost theirs gets it back when it is there again; until then
// the next that is pressed may take that place, as when somebody goes on with another one.
#pragma once
struct Seat { int port = -1; bool here = false; };
template <class S> inline void seat_players(S* s, int seats, const bool* on, const bool* pressed, int ports) {
    for (int n = 0; n < seats; n++) s[n].here = s[n].port >= 0 && on[s[n].port];
    for (int p = 0; p < ports; p++) {
        if (!on[p] || !pressed[p]) continue;
        S* to = nullptr; bool has = false;
        for (int n = 0; n < seats; n++) { has |= s[n].port == p; if (!to && s[n].port >= 0 && !s[n].here) to = s + n; }
        for (int n = 0; n < seats && !to; n++) if (s[n].port < 0) to = s + n;
        if (!has && to) { to->port = p; to->here = true; }
    }
}
