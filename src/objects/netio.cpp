#include "objects/netio.h"

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#elif !defined(__EMSCRIPTEN__)
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstdint>
#include <cstring>

namespace bloomoo::objects::netio {

#ifdef __EMSCRIPTEN__

int connectTcp(const std::string&, int) { return -1; }
int socketTcp() { return -1; }
bool connectIp(int, const std::string&, int) { return false; }
bool bindIp(int, const std::string&, int) { return false; }
bool listenFd(int, int) { return false; }
int acceptWait(int, int, std::string&) { return -2; }
long recvWait(int, char*, long, int) { return -1; }
bool sendAll(int, const std::string&) { return false; }
long readBlocking(int, char*, long) { return -1; }
void closeSocket(int) {}
void shutdownSocket(int) {}
std::string hostName() { return ""; }
std::string resolveIp(const std::string&) { return ""; }

#else

// what winsock names otherwise; the calls below are the same on both
#ifdef _WIN32
// a SOCKET is kept in an int: windows' handles stay small
using IoSize = int;
static const int kIntr = WSAEINTR, kAgain = WSAEWOULDBLOCK, kAborted = WSAECONNABORTED, kBothWays = SD_BOTH;
static int sockError() { return WSAGetLastError(); }
static int sockClose(int fd) { return closesocket((SOCKET)fd); }
static int sockPoll(pollfd* p, int timeoutMs) { return WSAPoll(p, 1, timeoutMs); }
// WSAStartup before the first call, once
static void sockStart() {
    static const int once = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d);
    }();
    (void)once;
}
#else
using IoSize = ssize_t;
static const int kIntr = EINTR, kAgain = EAGAIN, kAborted = ECONNABORTED, kBothWays = SHUT_RDWR;
static int sockError() { return errno; }
static int sockClose(int fd) { return close(fd); }
static int sockPoll(pollfd* p, int timeoutMs) { return poll(p, 1, timeoutMs); }
static void sockStart() {}
#endif

static void noSigPipe(int fd) {
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, (const char*)&one, sizeof one);
#else
    (void)fd;
#endif
}

int connectTcp(const std::string& host, int port) {
    if (host.empty()) return -1;
    sockStart();
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0) return -1;
    int fd = -1;
    for (addrinfo* p = res; p; p = p->ai_next) {
        fd = (int)socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd < 0) continue;
        noSigPipe(fd);
        if (connect(fd, p->ai_addr, (socklen_t)p->ai_addrlen) == 0) break;
        sockClose(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

int socketTcp() {
    sockStart();
    int fd = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (fd >= 0) noSigPipe(fd);
    return fd;
}

static bool toAddr(const std::string& ip, int port, sockaddr_in& a) {
    a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    return inet_pton(AF_INET, ip.c_str(), &a.sin_addr) == 1;
}

bool connectIp(int fd, const std::string& ip, int port) {
    sockaddr_in a;
    if (fd < 0 || !toAddr(ip, port, a)) return false;
    return connect(fd, (sockaddr*)&a, sizeof a) == 0;
}

bool bindIp(int fd, const std::string& ip, int port) {
    sockaddr_in a;
    if (fd < 0 || !toAddr(ip, port, a)) return false;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    return bind(fd, (sockaddr*)&a, sizeof a) == 0;
}

bool listenFd(int fd, int backlog) { return fd >= 0 && listen(fd, backlog) == 0; }

int acceptWait(int fd, int timeoutMs, std::string& ip) {
    if (fd < 0) return -2;
    pollfd p{};
    p.fd = fd;
    p.events = POLLIN;
    int r = sockPoll(&p, timeoutMs);
    if (r == 0) return -1;
    if (r < 0) return sockError() == kIntr ? -1 : -2;
    if (p.revents & (POLLERR | POLLNVAL)) return -2;
    sockaddr_in a{};
    socklen_t n = sizeof a;
    int c = (int)accept(fd, (sockaddr*)&a, &n);
    if (c < 0) {
        int e = sockError();
        return (e == kAgain || e == kIntr || e == kAborted) ? -1 : -2;
    }
    noSigPipe(c);
    char buf[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &a.sin_addr, buf, sizeof buf);
    ip = buf;
    return c;
}

long recvWait(int fd, char* buf, long n, int timeoutMs) {
    if (fd < 0) return -1;
    pollfd p{};
    p.fd = fd;
    p.events = POLLIN;
    int r = sockPoll(&p, timeoutMs);
    if (r == 0) return -2;
    if (r < 0) return sockError() == kIntr ? -2 : -1;
    for (;;) {
        IoSize k = recv(fd, buf, (size_t)n, 0);
        if (k < 0 && sockError() == kIntr) continue;
        return (long)k;
    }
}

bool sendAll(int fd, const std::string& data) {
    if (fd < 0) return false;
    size_t off = 0;
    while (off < data.size()) {
#ifdef MSG_NOSIGNAL
        IoSize n = send(fd, data.data() + off, data.size() - off, MSG_NOSIGNAL);
#else
        IoSize n = send(fd, data.data() + off, data.size() - off, 0);
#endif
        if (n < 0) {
            if (sockError() == kIntr) continue;
            return false;
        }
        off += (size_t)n;
    }
    return true;
}

long readBlocking(int fd, char* buf, long n) {
    if (fd < 0) return -1;
    for (;;) {
        IoSize r = recv(fd, buf, (size_t)n, 0);
        if (r < 0 && sockError() == kIntr) continue;
        return (long)r;
    }
}

void closeSocket(int fd) {
    if (fd >= 0) sockClose(fd);
}

void shutdownSocket(int fd) {
    if (fd >= 0) shutdown(fd, kBothWays);
}

std::string hostName() {
    sockStart();
    char buf[256] = {};
    if (gethostname(buf, sizeof buf - 1) != 0) return "";
    return buf;
}

std::string resolveIp(const std::string& host) {
    if (host.empty()) return "";
    sockStart();
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return "";
    char buf[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &((sockaddr_in*)res->ai_addr)->sin_addr, buf, sizeof buf);
    freeaddrinfo(res);
    return buf;
}

#endif

std::string& hostIpOverride() {
    static std::string ip;
    return ip;
}

std::string hostIp() { return hostIpOverride().empty() ? resolveIp(hostName()) : hostIpOverride(); }

}
