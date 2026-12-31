// The Wii's network (net.cpp)
#pragma once
#include <cstdint>
enum { NET_MESSAGES = 20, NET_CLOCK, NET_CONFIG, NET_SOCKETS, NET_SECURE, NET_END };  // what its devices are called once open
#ifdef NET_TESTS                                      // MORE=-DNET_TESTS for tools/build.sh: a program for tests against a server of one's own
bool net_there();                                     // such a server is named
#else
inline constexpr bool net_there() { return false; }   // what is handed out reaches no server at all
#endif
void net_start(void (*done)(uint32_t request, int32_t result));
void net_request(uint32_t r);
const char* net_serial();                             // the console's number, nine digits
