#pragma once
// CXSocket as the dll's export-only functions see it: getWindow, getHandle, the static initialize
// and send (CNetworkPeer::send's target). the port's live net code (net.cpp, netio) keeps bare
// socket handles and makes no CXSocket; this one's winsock calls go through SocketOs, whose port
// implementation refuses each (strictCrash under BLOOMOO_STRICT=1, the guard takes the call's
// failure), so no test opens a socket. N and W the same code (masked). unreachable in RiKN/RiKwA:
// no reference but the export table
#include <cstdint>
#include <optional>
#include <string>

namespace bloomoo::objects {

struct SocketOs {
    virtual ~SocketOs() = default;
    virtual int wsaStartup(uint16_t version) = 0;                       // ws2_32 115
    virtual std::optional<std::string> gethostname(int32_t n) = 0;      // ws2_32 57: nullopt, buffer left
    virtual const void* gethostbyname(const std::string& name) = 0;     // ws2_32 52
    virtual int32_t send(intptr_t s, const std::string& buf) = 0;       // ws2_32 19 (flags 0)
};
SocketOs& refusedSocketOs();

struct XSocket {
    void* window = nullptr;  // +0x10
    intptr_t handle = 0;     // +0x14, socket(AF_INET, SOCK_STREAM, 0) in the window ctor
    // getWindow N 0x10014ec0 / W 0x10014f50: +0x10; getHandle N 0x10014ed0 / W 0x10014f60: +0x14
    void* getWindow() const { return window; }
    intptr_t getHandle() const { return handle; }
    // send(CNetMessage*) N 0x100e86b0 / W 0x100e8730 (vt 0x3c): ws2_32 send(+0x14, the buffer
    // +0xc, its length +8, 0), the message deleted (vt 0 (1)), sent == the length
    bool send(const std::string& msg, SocketOs& os = refusedSocketOs()) const;
    // CXSocket::hostname (0x1024b27c) and host_info (0x1024b278)
    static std::string& hostname();
    static const void*& hostInfo();
    // static initialize N 0x100e7e10 / W 0x100e7e90: WSAStartup(2, the WSADATA on the stack),
    // gethostname(0x100 stack bytes, 0x100), hostname = those bytes, host_info =
    // gethostbyname(hostname's buffer); no result looked at. a gethostname that wrote nothing
    // leaves the stack's bytes: strict stop, the guard ""
    static void initialize(SocketOs& os = refusedSocketOs());
};

}
