#pragma once
// the raw socket layer under CXSocket (winsock ordinals) and WinInet: posix on the desktop.
// the web build has no raw sockets; every call fails there the way a machine without a
// network does. nothing above this file is platform code
#include <string>

namespace bloomoo::objects::netio {

// blocking connect to a host name or dotted address, -1 on failure (INTERNET's http)
int connectTcp(const std::string& host, int port);
// winsock socket(AF_INET, SOCK_STREAM, 0), -1 on failure
int socketTcp();
// connect(fd, a.b.c.d:port) == 0
bool connectIp(int fd, const std::string& ip, int port);
// bind(fd, ip:port) == 0 / listen(fd, backlog) == 0
bool bindIp(int fd, const std::string& ip, int port);
bool listenFd(int fd, int backlog);
// accept with a wait; the peer's address in ip. -1 when nothing came in the time, -2 on an
// error (the listener went away)
int acceptWait(int fd, int timeoutMs, std::string& ip);
// recv up to n bytes with a wait: >0 bytes, 0 the peer closed, -1 an error, -2 nothing yet
long recvWait(int fd, char* buf, long n, int timeoutMs);
// send(fd, data) == size
bool sendAll(int fd, const std::string& data);
// blocking read of up to n bytes, 0 at the end, -1 on error
long readBlocking(int fd, char* buf, long n);
void closeSocket(int fd);
// wakes a blocked reader on another thread
void shutdownSocket(int fd);
// gethostname (CXSocket::initialize 0x100076fd keeps it in `hostname`)
std::string hostName();
// gethostbyname + inet_ntoa of the first address, "" when it does not resolve
std::string resolveIp(const std::string& host);
// the address the server binds to: resolveIp(hostName()) like the dll, unless a test set
// hostIpOverride (a stale dns entry for the host name would point at another machine)
std::string hostIp();
std::string& hostIpOverride();

}
