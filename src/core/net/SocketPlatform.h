#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using SocketLength = int;
inline bool connectPending() { return WSAGetLastError() == WSAEWOULDBLOCK; }
inline bool selectable(SOCKET s) { return s != INVALID_SOCKET; }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

using SocketLength = socklen_t;
using SOCKET = int;
constexpr int INVALID_SOCKET = -1;
constexpr int SOCKET_ERROR = -1;
constexpr int SD_BOTH = SHUT_RDWR;
constexpr int SD_SEND = SHUT_WR;
constexpr int WSAEWOULDBLOCK = EWOULDBLOCK;
constexpr int WSAECONNRESET = ECONNRESET;
inline int closesocket(int fd) { return ::close(fd); }
inline int WSAGetLastError() { return errno; }
inline bool connectPending() { return errno == EINPROGRESS || errno == EALREADY; }
inline bool selectable(SOCKET s) { return s >= 0 && s < FD_SETSIZE; }
#endif

inline bool socketTimeout(SOCKET s, int option, long long ms) {
    if (ms < 1) ms = 1;
#ifdef _WIN32
    const DWORD value = static_cast<DWORD>(ms);
#else
    const timeval value{static_cast<time_t>(ms / 1000), static_cast<suseconds_t>((ms % 1000) * 1000)};
#endif
    return setsockopt(s, SOL_SOCKET, option, reinterpret_cast<const char*>(&value), sizeof(value)) == 0;
}

inline bool socketTimeouts(SOCKET s, long long ms) {
    return socketTimeout(s, SO_RCVTIMEO, ms) && socketTimeout(s, SO_SNDTIMEO, ms);
}
