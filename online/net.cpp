// The calls curl makes that a PS3's libraries lack
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <net/net.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>

extern "C" {
// ---- names of computers: IPv4 only
int getaddrinfo(const char* name, const char* service, const addrinfo* want, addrinfo** out) {
    struct Both { addrinfo info; sockaddr_in at; };
    in_addr a{}; if (!name) a.s_addr = want && want->ai_flags & 1 ? INADDR_ANY : htonl(INADDR_LOOPBACK);
    else if (!inet_aton(name, &a)) { hostent* h = gethostbyname(name);
        if (!h || h->h_addrtype != AF_INET || !h->h_addr_list || !h->h_addr_list[0]) return -2; std::memcpy(&a, h->h_addr_list[0], 4); }
    if (want && want->ai_family == AF_INET6) return -2;
    Both* b = static_cast<Both*>(std::calloc(1, sizeof(Both))); if (!b) return -10;
    b->at.sin_len = sizeof(b->at); b->at.sin_family = AF_INET; b->at.sin_addr = a; b->at.sin_port = htons(service ? std::atoi(service) : 0);
    b->info.ai_family = AF_INET; b->info.ai_socktype = want ? want->ai_socktype : 0; b->info.ai_protocol = want ? want->ai_protocol : 0; b->info.ai_addrlen = sizeof(b->at); b->info.ai_addr = reinterpret_cast<sockaddr*>(&b->at);
    *out = &b->info; return 0;
}
void freeaddrinfo(addrinfo* a) { std::free(a); }
int getnameinfo(const sockaddr*, socklen_t, char*, socklen_t, char*, socklen_t, int) { return -2; }

// ---- there is one process, and its files are told by whole paths
int pipe(int*) { errno = ENOSYS; return -1; }
int dup2(int, int) { errno = ENOSYS; return -1; }
long sysconf(int) { return 4096; }
int readlink(const char*, char*, size_t) { errno = EINVAL; return -1; }
void flockfile(FILE*) {}
void funlockfile(FILE*) {}
char* dirname(char* p) { char* e = p ? std::strrchr(p, '/') : nullptr; static char dot[] = "."; if (!e) return dot; if (e == p) p[1] = 0; else *e = 0; return p; }

}
