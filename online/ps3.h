// Put ahead of every file: what a PS3's C library lacks of what the core and its libraries call. There is no IPv6 on it: the
// names are there for the code to compile, a socket of that kind cannot be made and the core then goes on with IPv4.
#pragma once
#ifdef __cplusplus
#include <cmath>
extern "C" {
#endif
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <net/select.h>
#include <netdb.h>
#include <time.h>
#ifndef PATH_MAX
#define PATH_MAX 1024
#endif
#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 4
#endif
#ifndef CLOCK_UPTIME
#define CLOCK_UPTIME CLOCK_MONOTONIC
#endif
int ps3_clock(int, struct timespec*);
#define clock_gettime(c, t) ps3_clock(int(c), t)
int ps3_hostname(char*, unsigned long);
#define gethostname ps3_hostname
#ifndef IPPROTO_IPV6
#define IPPROTO_IPV6 41
#define IPV6_TCLASS 67
#define IPV6_V6ONLY 27
#define IPV6_UNICAST_HOPS 16
#endif
#ifndef SOMAXCONN
#define SOMAXCONN 16
#endif
#ifndef FIONBIO
#define FIONBIO 1
#define ioctl(s, what, on) setsockopt(s, SOL_SOCKET, SO_NBIO, on, sizeof(int))
#endif
struct addrinfo; int getaddrinfo(const char*, const char*, const struct addrinfo*, struct addrinfo**); void freeaddrinfo(struct addrinfo*);
#ifdef __cplusplus
}
namespace std { using ::round; using ::lround; using ::llround;
inline float round(float v) { return ::roundf(v); } inline double round(long v) { return double(v); } inline double round(long long v) { return double(v); } inline double round(int v) { return v; } inline float hypot(float a, float b) { return ::hypotf(a, b); } using ::hypot; }
typedef struct ps3_locale* locale_t;
inline locale_t uselocale(locale_t) { return nullptr; }
inline locale_t newlocale(int, const char*, locale_t) { return nullptr; }
#ifndef LC_ALL_MASK
#define LC_ALL_MASK 1
#endif
#endif
