// The Wii's network, as a game sees it: /dev/net/... of its other processor (the shape of the requests is Dolphin's
// Core/IOS/Network). For now it is for tests only: it is there when debug/server.txt names a server ("192.168.1.2 8080": its
// address and the port of its web server), every name leads to that one, and nothing outside of a home network is ever
// talked to. Without that file the game finds a console with no network, as before.
#include "net.h"
#include "ps3_runtime.h"
#include <cstdio>
#include <ctime>
#include <deque>
#include <list>
#include <net/net.h>
#include <net/poll.h>
#include <netinet/in.h>
#include <pthread.h>
#include <ppu-lv2.h>
#include <string>
#include <sys/socket.h>
#include <sysmodule/sysmodule.h>
#include <vector>

namespace {
enum { OPEN = 1, CLOSE, IOCTL = 6, IOCTLV };
enum { E_ACCES = 2, E_ADDRINUSE = 3, E_AGAIN = 6, E_ALREADY = 7, E_BADF = 8, E_CONNREFUSED = 14, E_CONNRESET = 15, E_HOSTUNREACH = 23, E_INPROGRESS = 26, E_INVAL = 28, E_ISCONN = 30, E_MFILE = 33, E_NETRESET = 39, E_NETUNREACH = 40, E_NOMEM = 49, E_NOTCONN = 56 };
uint32_t s_server, s_own; uint16_t s_web = 80; int s_there = -1; uint8_t s_mac[6]; char s_serial[10] = "123456789";
struct Socket { int host = -1; bool stream = false, noWait = false; enum { NEW, CONNECTING, CONNECTED } state = NEW; int32_t failed = 0; };
constexpr uint32_t MOST = 24; Socket s_sockets[MOST]; int32_t s_last;
struct Wait { uint32_t r; uint64_t until; };
std::list<Wait> s_waits; unsigned s_said;
#define SAY(...) do { if (s_said < 400) { s_said++; ps3_log("[net] " __VA_ARGS__); } } while (0)

bool home(uint32_t a) { return a >> 24 == 10 || a >> 20 == 0xAC1 || a >> 16 == 0xC0A8 || a >> 24 == 127; }
int32_t wrong(int e, bool data) {
    switch (e) {
        case NET_EBADF: return -E_BADF; case NET_EADDRINUSE: return -E_ADDRINUSE; case NET_ECONNRESET: return -E_CONNRESET; case NET_EISCONN: return -E_ISCONN; case NET_ENOTCONN: return -E_NOTCONN;
        case NET_EINPROGRESS: return -E_INPROGRESS; case NET_EALREADY: return -E_ALREADY; case NET_EACCES: return -E_ACCES; case NET_ECONNREFUSED: return -E_CONNREFUSED; case NET_ENETUNREACH: return -E_NETUNREACH;
        case NET_EHOSTUNREACH: return -E_HOSTUNREACH; case NET_ENOMEM: case NET_ENOBUFS: return -E_NOMEM; case NET_ENETRESET: return -E_NETRESET; case NET_EAGAIN: return data ? -E_AGAIN : -E_INPROGRESS;
    }
    return -1;
}
// debug/net.txt: every piece that goes over a connection, for tests
bool s_trace; void trace(const char* what, uint32_t fd, ssize_t n, const uint8_t* d) {
    static uint32_t none[MOST]; const int e = n < 0 ? net_errno : 0; if (!s_trace) return;
    // (and all of it, for the comparison with Dolphin: tools-local/compare.py)
    if (n > 0) if (FILE* f = fopen(PS3_USRDIR "/debug/net.log", "a")) { fprintf(f, "%s %u %d: ", what, unsigned(fd), int(n)); for (ssize_t i = 0; i < n && i < 6000; i++) if (d[i] >= 32 && d[i] < 127) fputc(d[i], f); else fprintf(f, "<%02x>", d[i]); fputc('\n', f); fclose(f); } if (n < 0 && fd < MOST && none[fd]++ > 2) { net_errno = e; return; } if (n >= 0 && fd < MOST) none[fd] = 0;
    char t[161]; int k = 0; for (; n > 0 && k < 160 && k < n; k++) t[k] = d[k] >= 32 && d[k] < 127 ? char(d[k]) : d[k] == 10 ? '|' : '.'; t[k] = 0; ps3_log("[net] %u %s %d (%d): %s\n", unsigned(fd), what, int(n), e, t); net_errno = e;
}
int32_t said(int32_t v) { s_last = v < 0 ? v : 0; return v; }
int32_t answer(ssize_t r, bool data) { return said(r >= 0 ? int32_t(r) : wrong(net_errno, data)); }
Socket* get(uint32_t fd) { return fd < MOST && s_sockets[fd].host >= 0 ? &s_sockets[fd] : nullptr; }
sockaddr_in address(uint32_t a) { sockaddr_in s; std::memset(&s, 0, sizeof s); s.sin_len = sizeof s; s.sin_family = AF_INET; s.sin_port = at<uint16_t>(a + 2); s.sin_addr.s_addr = at(a + 4); return s; }
void write(uint32_t a, const sockaddr_in& s) { at<uint8_t>(a) = 8; at<uint8_t>(a + 1) = 2; at<uint16_t>(a + 2) = s.sin_port; at(a + 4) = s.sin_addr.s_addr; }
bool allowed(const sockaddr_in& a) { if (home(a.sin_addr.s_addr)) return true; const uint32_t i = a.sin_addr.s_addr; SAY("%u.%u.%u.%u is not in this home: refused\n", unsigned(i >> 24), unsigned(i >> 16 & 255), unsigned(i >> 8 & 255), unsigned(i & 255)); return false; }

void close(uint32_t fd) { netClose(s_sockets[fd].host); s_sockets[fd] = {}; }
uint32_t own() {  // where the server would see us
    if (s_own) return s_own; const int s = netSocket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return 0x7F000001u;
    sockaddr_in a; std::memset(&a, 0, sizeof a); a.sin_len = sizeof a; a.sin_family = AF_INET; a.sin_port = 9; a.sin_addr.s_addr = s_server; netConnect(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
    socklen_t n = sizeof a; if (!netGetSockName(s, reinterpret_cast<sockaddr*>(&a), &n) && a.sin_addr.s_addr) s_own = a.sin_addr.s_addr; netClose(s);
    const uint32_t i = s_own ? s_own : 0x7F000001u; SAY("this console is %u.%u.%u.%u\n", unsigned(i >> 24), unsigned(i >> 16 & 255), unsigned(i >> 8 & 255), unsigned(i & 255)); return i;
}
bool settled(Socket& s) {  // has the connection come, or not come?
    pollfd p; p.fd = s.host; p.events = POLLOUT; p.revents = 0; if (netPoll(&p, 1, 0) <= 0) return false;
    int e = 0; socklen_t n = sizeof e; netGetSockOpt(s.host, SOL_SOCKET, SO_ERROR, &e, &n); s.failed = e ? wrong(e, false) : 0; s.state = e ? Socket::NEW : Socket::CONNECTED; return true;
}
int32_t connecting(uint32_t r, uint32_t in, bool first, bool& later) {
    Socket* const s = get(at(in)); if (!s) return -E_BADF;
    if (s->state == Socket::CONNECTED) return first ? -E_ISCONN : 0;
    if (s->state == Socket::CONNECTING) { if (!settled(*s)) { if (s->noWait) return -E_ALREADY; later = true; return 0; } if (s->failed) return s->failed; return first ? -E_ISCONN : 0; }
    sockaddr_in a = address(in + 8); if (!allowed(a)) return -E_NETUNREACH;
    SAY("connect %u to %08x:%u%s\n", unsigned(at(in)), unsigned(a.sin_addr.s_addr), unsigned(a.sin_port), s->noWait ? "" : ", waits");
    if (a.sin_addr.s_addr == s_server && a.sin_port == 80) a.sin_port = s_web;
    if (netConnect(s->host, reinterpret_cast<sockaddr*>(&a), sizeof a) >= 0) { s->state = Socket::CONNECTED; return 0; }
    const int e = net_errno; if (e != NET_EINPROGRESS && e != NET_EALREADY && e != NET_EAGAIN) return e == NET_EISCONN ? 0 : wrong(e, false);
    s->state = Socket::CONNECTING; if (s->noWait) return -E_INPROGRESS; later = true; return 0;
}
int32_t polling(uint32_t in, uint32_t out, uint32_t n, bool& later) {
    n /= 12; if (!n || n > MOST) return -E_INVAL; pollfd p[MOST]; uint32_t which[MOST], live = 0; int32_t ready = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t e = at(out + 12 * i + 4); Socket* const s = get(at(out + 12 * i)); at(out + 12 * i + 8) = 0; if (!s) { at(out + 12 * i + 8) = 0x80; ready++; continue; }
        p[live].fd = s->host; p[live].events = short((e & 3 ? POLLIN : 0) | (e & 4 ? POLLPRI : 0) | (e & 8 ? POLLOUT : 0)); p[live].revents = 0; which[live++] = i;
    }
    if (live && netPoll(p, live, 0) > 0) for (uint32_t k = 0; k < live; k++) if (const int v = p[k].revents) { ready++;
        at(out + 12 * which[k] + 8) = (v & (POLLRDNORM | POLLIN) ? 1 : 0) | (v & POLLRDBAND ? 2 : 0) | (v & POLLPRI ? 4 : 0) | (v & (POLLOUT | POLLWRNORM) ? 8 : 0) | (v & POLLERR ? 0x20 : 0) | (v & POLLHUP ? 0x40 : 0) | (v & POLLNVAL ? 0x80 : 0); }
    if (s_trace) for (uint32_t i = 0; i < n; i++) { static uint32_t was[MOST]; const uint32_t fd = at(out + 12 * i), now = 1 + (at(out + 12 * i + 4) << 16 | at(out + 12 * i + 8)); if (fd < MOST && was[fd] != now) { was[fd] = now; ps3_log("[net] poll %u: asks %x, is %x, of %u, may wait %d ms\n", unsigned(fd), unsigned(at(out + 12 * i + 4)), unsigned(at(out + 12 * i + 8)), unsigned(n), int(at(in + 4))); } }
    if (!ready && at<int64_t>(in)) later = true; return ready;
}
int level(uint32_t v) { return v == 0xFFFF ? SOL_SOCKET : int(v); }
int option(uint32_t v) { return v == 0x1008 ? SO_TYPE : v == 0x1009 ? SO_ERROR : int(v); }
std::string text(uint32_t a, uint32_t n) { a = cached(a); if (!inRam(a, 1)) return {}; const char* p = reinterpret_cast<const char*>(ram(a)); return std::string(p, strnlen(p, n ? n : 256)); }
bool number(const std::string& s, uint32_t& v) { unsigned a, b, c, d; char x; if (sscanf(s.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &x) != 4 || (a | b | c | d) > 255) return false; v = a << 24 | b << 16 | c << 8 | d; return true; }
uint32_t look(const std::string& name) { uint32_t v; if (number(name, v)) return v; SAY("%s: our own server\n", name.c_str()); return s_server; }

int32_t sockets(uint32_t r, bool first, bool& later) {
    const uint32_t cmd = at(r + 12), in = cached(at(r + 16)), inN = at(r + 20), out = cached(at(r + 24)), outN = at(r + 28); Socket* const s = inN >= 4 && inRam(in, 4) ? get(at(in)) : nullptr;
    switch (cmd) {
        case 1: return -E_INVAL;
        case 2: { if (!s) return -E_BADF; const sockaddr_in a = address(in + 8); SAY("bind %u to port %u\n", unsigned(at(in)), unsigned(a.sin_port)); return answer(netBind(s->host, reinterpret_cast<const sockaddr*>(&a), sizeof a), false); }
        case 3: if (!s) return -E_BADF; close(at(in)); return 0;
        case 4: return said(connecting(r, in, first, later));
        case 5: if (!s) return -E_BADF; if (at(in + 4) == 3) return s->noWait ? 4 : 0; if (at(in + 4) == 4) s->noWait = at(in + 8) & 4; return 0;
        case 6: case 7: { if (!s || outN < 8) return -E_BADF; sockaddr_in a; std::memset(&a, 0, sizeof a); socklen_t n = sizeof a; const int e = cmd == 7 ? netGetSockName(s->host, reinterpret_cast<sockaddr*>(&a), &n) : netGetPeerName(s->host, reinterpret_cast<sockaddr*>(&a), &n); if (e >= 0) write(out, a); return answer(e, false); }
        case 8: { Socket* const o = get(at(out)); if (!o) return -E_BADF; int v = 0; socklen_t n = 4; const int e = netGetSockOpt(o->host, level(at(out + 4)), option(at(out + 8)), &v, &n); if (at(out + 8) == 0x1009 && v) v = -wrong(v, false); at(out + 12) = 4; at(out + 16) = uint32_t(v); return answer(e, false); }
        case 9: { if (!s) return -E_BADF; uint32_t n = at(in + 12); if (n > inN - 16) n = inN - 16; if (netSetSockOpt(s->host, level(at(in + 4)), option(at(in + 8)), ram(in + 16), n) < 0) SAY("option %x of level %x: not here\n", unsigned(at(in + 8)), unsigned(at(in + 4))); return 0; }
        case 10: return s ? answer(netListen(s->host, int(at(in + 4))), false) : -E_BADF;
        case 11: return polling(in, out, outN, later);
        case 14: if (!s) return -E_BADF; return s->stream ? answer(netShutdown(s->host, int(at(in + 4))), false) : 0;
        case 15: {
            const uint32_t type = at(in + 4); uint32_t i = 0; while (i < MOST && s_sockets[i].host >= 0) i++; if (i == MOST) return -E_MFILE; if (at(in) != 2 || type < 1 || type > 2) return -E_INVAL;
            const int h = netSocket(AF_INET, type == 1 ? SOCK_STREAM : SOCK_DGRAM, 0); if (h < 0) return answer(h, false);
            int yes = 1; netSetSockOpt(h, SOL_SOCKET, SO_NBIO, &yes, sizeof yes); s_sockets[i] = {}; s_sockets[i].host = h; s_sockets[i].stream = type == 1; SAY("socket %u, %s\n", unsigned(i), type == 1 ? "TCP" : "UDP"); return int32_t(i);
        }
        case 16: return int32_t(own());
        case 17: {
            const std::string n = text(in, inN); std::memset(ram(out), 0, outN < 0x460 ? outN : 0x460); std::memcpy(ram(out + 16), n.c_str(), n.size() < 240 ? n.size() : 239);
            at(out) = out + 16; at<uint16_t>(out + 8) = 2; at<uint16_t>(out + 10) = 4; at(out + 12) = out + 0x340; at(out + 0x110) = look(n); at(out + 0x340) = out + 0x110; at(out + 4) = out + 0x344; return 0;
        }
        case 20: return s_last;
        case 21: { uint32_t v; if (!number(text(in, inN), v)) return 0; at(out) = v; return 1; }
        case 22: { uint32_t v; if (!number(text(in, inN), v)) return 0; at(out + 4) = v; return 1; }
        case 23: snprintf(reinterpret_cast<char*>(ram(out)), outN, "%u.%u.%u.%u", ram(in)[8], ram(in)[9], ram(in)[10], ram(in)[11]); return 0;
        case 30: case 31: return 0;
    }
    SAY("request %u: not here\n", unsigned(cmd)); return -E_INVAL;
}
struct Part { uint32_t at, n; };
int32_t more(uint32_t r, bool first, bool& later) {
    const uint32_t cmd = at(r + 12), ins = at(r + 16), outs = at(r + 20), v = cached(at(r + 24)); if (ins > 8 || outs > 8) return -E_INVAL; Part p[16]; std::memset(p, 0, sizeof p); for (uint32_t i = 0; i < ins + outs; i++) p[i] = {cached(at(v + 8 * i)), at(v + 8 * i + 4)}; const Part *in = p, *out = p + ins;
    switch (cmd) {
        case 12: {
            Socket* const s = get(at(in[0].at)); if (!s) return -E_BADF; const uint32_t f = at(in[0].at + 4); const bool who = outs > 1 && out[1].at && out[1].n >= 8; sockaddr_in a; std::memset(&a, 0, sizeof a); socklen_t n = sizeof a; char none;
            const ssize_t got = netRecvFrom(s->host, out[0].n ? static_cast<void*>(ram(out[0].at)) : &none, out[0].n, int(f & 3), who ? reinterpret_cast<sockaddr*>(&a) : nullptr, who ? &n : nullptr);
            if (got < 0 && net_errno == NET_EAGAIN && !s->noWait && !(f & 4)) { later = true; return 0; } trace("got", at(in[0].at), got, ram(out[0].at)); if (got >= 0 && who) write(out[1].at, a); return answer(got, true);
        }
        case 13: {
            Socket* const s = get(at(in[1].at)); if (!s) return -E_BADF; const uint32_t f = at(in[1].at + 4); const bool where = at(in[1].at + 8); const sockaddr_in a = address(in[1].at + 12); if (where && !allowed(a)) return -E_NETUNREACH;
            const ssize_t sent = netSendTo(s->host, ram(in[0].at), in[0].n, int(f & 1), where ? reinterpret_cast<const sockaddr*>(&a) : nullptr, where ? sizeof a : 0);
            if (sent < 0 && net_errno == NET_EAGAIN && !s->noWait && !(f & 4)) { later = true; return 0; } trace("sent", at(in[1].at), sent, ram(in[0].at)); return answer(sent, true);
        }
        case 24: {
            uint32_t v4 = look(text(in[0].at, in[0].n)), port = 0; if (ins > 1 && in[1].n) port = uint32_t(atoi(text(in[1].at, in[1].n).c_str())); uint32_t type = 0; if (ins > 2 && in[2].n >= 12) type = at(in[2].at + 8); const uint32_t o = out[0].at; if (out[0].n < 0x47C) return -E_INVAL;
            std::memset(ram(o), 0, out[0].n); at(o + 4) = 2; at(o + 8) = type; at(o + 16) = 8; at(o + 0x18) = o + 0x460; at<uint8_t>(o + 0x460) = 8; at<uint8_t>(o + 0x461) = 2; at<uint16_t>(o + 0x462) = uint16_t(port); at(o + 0x464) = v4; return 0;
        }
        case 26: case 29: return 0;
        case 27: for (uint32_t i = 0; i < MOST; i++) if (s_sockets[i].host >= 0) close(i); return 0;
        case 28: {
            const uint32_t what = at(in[0].at + 4), o = out[0].at, n = out[0].n; switch (what) {
                case 0xB003: at(o) = s_server; if (n >= 8) at(o + 4) = s_server; return 0;
                case 0x1004: std::memcpy(ram(o), s_mac, n < 6 ? n : 6); return 0;
                case 0x4003: if (outs > 1 && out[1].at) at(out[1].at) = 12; at(o) = own(); if (n >= 12) { at(o + 4) = 0xFFFFFF00u; at(o + 8) = own() | 0xFF; } return 0;
                case 0x4006: if (n >= 24) { std::memset(ram(o), 0, 24); at(o + 12) = 1; } if (outs > 1 && out[1].at) at(out[1].at) = 24; return 0;
            }
            at(o) = what == 0x1005 || what == 0x4002 ? 1 : what == 0x3001 ? 0x10 : what == 0x4005 ? 0x20 : what == 0x6003 || what == 0x600A || what == 0x600C ? 0x80 : what == 0xB002 ? 2 : 0; return 0;
        }
    }
    SAY("request %u with lists: not here\n", unsigned(cmd)); return -E_INVAL;
}
uint64_t wiiNumber() {  // the number a console's messages go to, from its id (Dolphin: NWC24MakeUserID; its model is 7, unknown, as there: 2227537699606042)
    static const uint8_t one[16] = {4, 11, 7, 9, 15, 1, 13, 3, 12, 2, 6, 14, 8, 0, 10, 5}, two[8] = {1, 5, 0, 4, 2, 3, 6, 7}; const uint64_t was = uint64_t(1) << 50 | uint64_t(7) << 47 | uint64_t(0x0403AC68u) << 15; uint64_t m = was;
    for (int i = 0; i <= 42; i++) if (m >> (52 - i) & 1) m ^= 0x635ull << (42 - i);
    m = (was | (m & 0xFFFFFFFFu)) ^ 0xB3B3B3B3B3B3ull; m = m >> 10 | (m & 0x3FF) << 43;
    for (int i = 0; i <= 5; i++) { const uint8_t b = uint8_t(m >> 8 * i); m = (m & ~(0xFFull << 8 * i)) | uint64_t(one[b >> 4] << 4 | one[b & 15]) << 8 * i; }
    const uint64_t c = m; for (int i = 0; i <= 5; i++) m = (m & ~(0xFFull << 8 * two[i])) | (c >> 8 * i & 0xFF) << 8 * two[i];
    m &= 0x1FFFFFFFFFFFFFull; m = m << 1 | (m >> 52 & 1); m ^= 0x5E5E5E5E5E5Eull; return m & 0x1FFFFFFFFFFFFFull;
}
int64_t s_shift; uint32_t s_rtc;
int32_t clockAnswers(uint32_t cmd, uint32_t in, uint32_t inN, uint32_t out, uint32_t outN) {
    const uint64_t now = uint64_t(int64_t(time(nullptr)) + s_shift); if (outN >= 4) at(out) = 0;
    if (cmd == 0x14 && outN >= 12) { at(out + 4) = uint32_t(now >> 32); at(out + 8) = uint32_t(now); }
    if (cmd == 0x15 && inN >= 8) s_shift = int64_t(uint64_t(at(in)) << 32 | at(in + 4)) - int64_t(time(nullptr));
    if (cmd == 0x17 && inN >= 4) s_rtc = at(in);
    if (cmd == 0x18 && outN >= 12) { const uint64_t d = now - s_rtc; at(out + 4) = uint32_t(d >> 32); at(out + 8) = uint32_t(d); }
    return cmd == 0x16 ? -9 : 0;
}
int32_t messages(uint32_t cmd, uint32_t out, uint32_t outN) {
    if (outN >= 4) std::memset(ram(out), 0, outN); if (cmd == 4 && outN >= 12) { at(out + 4) = 1; at(out + 8) = 2; }
    if (cmd == 15 && outN >= 16) { const uint64_t n = wiiNumber(); at(out + 4) = uint32_t(n >> 32); at(out + 8) = uint32_t(n); at(out + 12) = 1; } return 0;
}
void config(uint32_t a, uint32_t n) { std::memset(ram(a), 0, n); if (n < 24) return; at(a) = 1; at<uint8_t>(a + 4) = 2; at<uint8_t>(a + 5) = 30; at<uint8_t>(a + 6) = 7; at<uint8_t>(a + 8) = 0xA7; at<uint8_t>(a + 9) = 3; std::memcpy(ram(a + 10), "PS3", 3); }
int32_t manage(uint32_t r) {
    const uint32_t cmd = at(r + 12), ins = at(r + 16), outs = at(r + 20), v = cached(at(r + 24)); const auto out = [&](uint32_t i) { return Part{i < outs ? cached(at(v + 8 * (ins + i))) : 0, i < outs ? at(v + 8 * (ins + i) + 4) : 0}; }; const auto word = [&](uint32_t i, uint32_t o, uint32_t w) { const Part p = out(i); if (p.n >= o + 4) at(p.at + o) = w; };
    switch (cmd) {
        case 1: word(0, 0, 0); word(0, 4, 1); return 0; case 2: word(0, 0, 0); return 0;
        case 3: case 5: config(out(0).at, out(0).n); word(1, 0, 0); word(1, 4, 0); return 0;
        case 7: word(0, 0, 0); word(0, 4, 3); return 0;
        case 8: if (out(1).n >= 6) std::memcpy(ram(out(1).at), s_mac, 6); word(0, 0, 0); return 0;
    }
    word(outs > 1 ? 1 : 0, 0, 0); return 0;
}
bool handle(uint32_t r, int32_t& result, bool first) {  // no: not yet
    bool later = false; const uint32_t cmd = at(r), fd = at(r + 8); result = 0; if (cmd == CLOSE) return true;
    if (fd == NET_SOCKETS) result = cmd == IOCTL ? sockets(r, first, later) : cmd == IOCTLV ? more(r, first, later) : -101;
    else if (fd == NET_CONFIG) result = cmd == IOCTLV ? manage(r) : 0;
    else if (fd == NET_CLOCK || fd == NET_MESSAGES) {
        uint32_t c = at(r + 12), in = cached(at(r + 16)), inN = at(r + 20), out = cached(at(r + 24)), outN = at(r + 28);
        if (cmd == IOCTLV) { const uint32_t ins = in ? at(r + 16) : 0, outs = at(r + 20), v = out; in = ins ? cached(at(v)) : 0; inN = ins ? at(v + 4) : 0; out = outs ? cached(at(v + 8 * ins)) : 0; outN = outs ? at(v + 8 * ins + 4) : 0; }
        if (!out) outN = 0; if (!in) inN = 0; result = fd == NET_CLOCK ? clockAnswers(c, in, inN, out, outN) : messages(c, out, outN);
    } else if (cmd == IOCTLV) { SAY("a secure connection is asked for (%u): not here\n", unsigned(at(r + 12))); const uint32_t outs = at(r + 20), v = cached(at(r + 24)); if (outs && at(v + 8 * at(r + 16) + 4) >= 4) at(cached(at(v + 8 * at(r + 16)))) = uint32_t(-9); }
    return !later;
}
struct Lock { pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; void lock() { pthread_mutex_lock(&m); } void unlock() { pthread_mutex_unlock(&m); } } s_lock; std::deque<uint32_t> s_list; uint32_t s_bell; void (*s_done)(uint32_t, int32_t);
uint64_t until(uint32_t r) {  // when a request that waits has waited enough
    if (at(r) == IOCTL && at(r + 8) == NET_SOCKETS && at(r + 12) == 11) { const int64_t ms = at<int64_t>(cached(at(r + 16))); return ms < 0 || ms > 86400000 ? ~0ull : ticks() + uint64_t(ms) * (TICKS / 1000); }
    if (at(r) == IOCTL && at(r + 12) == 4) return ticks() + 10 * TICKS; return ~0ull;
}
bool sameSocket(uint32_t r, uint32_t fd) { if (at(r) == IOCTL) return at(r + 12) == 4 && at(cached(at(r + 16))) == fd; return at(cached(at(cached(at(r + 24)) + (at(r + 12) == 13 ? 8 : 0)))) == fd; }
void* work(void*) {
    for (;;) {
        uint32_t r = 0; s_lock.lock(); if (!s_list.empty()) { r = s_list.front(); s_list.pop_front(); } s_lock.unlock(); int32_t result;
        if (r) {
            if (at(r) == IOCTL && at(r + 8) == NET_SOCKETS && at(r + 12) == 3) { const uint32_t fd = at(cached(at(r + 16))); for (auto i = s_waits.begin(); i != s_waits.end();) if (!(at(i->r) == IOCTL && at(i->r + 12) == 11) && sameSocket(i->r, fd)) { s_done(i->r, -E_NOTCONN); i = s_waits.erase(i); } else ++i; }
            if (handle(r, result, true)) s_done(r, result); else s_waits.push_back({r, until(r)}); continue;
        }
        lv2syscall2(92, s_bell, s_waits.empty() ? 0 : 1000);  // a thousandth of a second, while something waits
        for (auto i = s_waits.begin(); i != s_waits.end();) { const bool ready = handle(i->r, result, false); if (!ready && ticks() < i->until) { ++i; continue; } if (!ready) result = at(i->r + 12) == 4 ? -E_NETUNREACH : 0; s_done(i->r, result); i = s_waits.erase(i); }
    }
}
}
#ifdef NET_TESTS
bool net_there() {
    if (s_there >= 0) return s_there; s_there = 0; FILE* f = fopen(PS3_USRDIR "/debug/server.txt", "r"); if (!f) return false; char a[64] = ""; unsigned port = 80; const int n = fscanf(f, "%63s %u", a, &port); fclose(f);
    if (n < 1 || !number(a, s_server) || !home(s_server)) { ps3_log("[net] debug/server.txt names no address in this home\n"); return false; } s_web = uint16_t(port);
    // who this console is: made up once, as Dolphin does it
    if (FILE* i = fopen(PS3_USRDIR "/console.txt", "r")) { unsigned m[3]; if (fscanf(i, "%9s %2x%2x%2x", s_serial, &m[0], &m[1], &m[2]) == 4) { for (int k = 0; k < 3; k++) s_mac[3 + k] = uint8_t(m[k]); } fclose(i); }
    if (!(s_mac[3] | s_mac[4] | s_mac[5])) { uint64_t x = ticks() * 0x9E3779B97F4A7C15ull ^ uint64_t(time(nullptr)) * 0xD1B54A32D192ED03ull; x ^= x >> 29; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 32; snprintf(s_serial, sizeof s_serial, "%09u", unsigned(x % 1000000000u)); for (int k = 0; k < 3; k++) s_mac[3 + k] = uint8_t(x >> (32 + 8 * k)) | 1;
        if (FILE* o = fopen(PS3_USRDIR "/console.txt", "w")) { fprintf(o, "%s %02x%02x%02x\n", s_serial, s_mac[3], s_mac[4], s_mac[5]); fclose(o); } }
    s_mac[0] = 0x00; s_mac[1] = 0x17; s_mac[2] = 0xAB; ps3_log("[net] a server for tests: %s, web port %u\n", a, port); if (FILE* t = fopen(PS3_USRDIR "/debug/net.txt", "r")) { s_trace = true; fclose(t); } s_there = 1; return true;
}
#endif
const char* net_serial() { net_there(); return s_serial; }
void net_start(void (*done)(uint32_t, int32_t)) {
    s_done = done; sysModuleLoad(SYSMODULE_NET); const int e = netInitialize(); if (e) ps3_log("[net] the console's network says %08x\n", unsigned(e));
    struct { uint32_t protocol, shared; uint64_t key; int32_t flags; uint32_t pad; char name[8]; } a = {2, 0x200, 0, 0, 0, "net"}; lv2syscall4(90, uint64_t(uintptr_t(&s_bell)), uint64_t(uintptr_t(&a)), 0, 0x7FFF);
    pthread_attr_t t; pthread_attr_init(&t); pthread_attr_setstacksize(&t, 64 << 10); pthread_t h; if (pthread_create(&h, &t, work, nullptr)) ps3_fatal("%s", "cannot start a thread for the network");
}
void net_request(uint32_t r) { s_lock.lock(); s_list.push_back(r); s_lock.unlock(); lv2syscall2(94, s_bell, 1); }
