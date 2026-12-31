// All there is of the network here: a file from the internet, handed on piece by piece as it comes, from any place in it
#include "../ps3/src/online.h"
#include <curl/curl.h>
#include <cstdio>
#include <stdio.h>
#include <cstring>
#include <string>
#include <net/net.h>
#include <net/netctl.h>
#include <sysmodule/sysmodule.h>
#include <sys/socket.h>
namespace {
void online_network() {
    static bool done; if (done) return; done = true;
    const int module = sysModuleLoad(SYSMODULE_NET), sockets = netInitialize(), info = netCtlInit();
    char t[96]; snprintf(t, sizeof t, "the console's network: module %x, sockets %x, info %x", unsigned(module), unsigned(sockets), unsigned(info)); online_say(t);
}
struct Way { CURL* c; uint64_t from, all; bool known; bool (*got)(void*, const uint8_t*, uint32_t, uint64_t); void* with; bool refused; };
size_t take(char* p, size_t n, size_t m, void* to) {
    Way& w = *static_cast<Way*>(to);
    if (!w.known) {  // an answer that begins somewhere else, or is no file, is of no use
        long http = 0; curl_off_t size = -1; curl_easy_getinfo(w.c, CURLINFO_RESPONSE_CODE, &http); curl_easy_getinfo(w.c, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &size);
        if (http != 206 && !(http == 200 && !w.from)) return 0;
        w.known = true; w.all = size > 0 ? w.from + uint64_t(size) : 0;
    }
    if (!w.got(w.with, reinterpret_cast<const uint8_t*>(p), uint32_t(n * m), w.all)) { w.refused = true; return 0; }
    return n * m;
}
int waits_never(void*, curl_socket_t s, curlsocktype) { int on = 1; setsockopt(s, SOL_SOCKET, SO_NBIO, &on, sizeof on); int room = 256 << 10; setsockopt(s, SOL_SOCKET, SO_RCVBUF, &room, sizeof room); return CURL_SOCKOPT_OK; }
}
bool online_connected() { online_network(); s32 at = 0; return !netCtlGetState(&at) && at == 3; }
int online_fetch(const char* url, const char* proofs, uint64_t from, bool (*got)(void*, const uint8_t*, uint32_t, uint64_t), void* with) {
    static const bool up = !curl_global_init(CURL_GLOBAL_ALL); CURL* c = up ? curl_easy_init() : nullptr; if (!c) return -1;
    Way w{c, from, 0, false, got, with, false}; char range[32]; snprintf(range, sizeof range, "%llu-", (unsigned long long)from);
    curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_USERAGENT, "curl"); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS)); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, long(CURLPROTO_HTTPS)); curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L); curl_easy_setopt(c, CURLOPT_CAINFO, proofs);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 200L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L); curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 128L << 10);
    if (from) curl_easy_setopt(c, CURLOPT_RANGE, range);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, take); curl_easy_setopt(c, CURLOPT_WRITEDATA, &w); curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, waits_never);
    const CURLcode e = curl_easy_perform(c); long http = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &http); curl_easy_cleanup(c);
    char t[96]; snprintf(t, sizeof t, "a download from %llu: %d, %ld", (unsigned long long)from, int(e), http); online_say(t);
    return w.refused ? 0 : e ? int(e) : 0;
}
