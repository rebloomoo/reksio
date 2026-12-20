#include "objects/xsocket.h"

#include "objects/behaviour.h"

namespace bloomoo::objects {

namespace {
void refuse(const char* what) {
    if (strictMode()) strictCrash(what);
}

struct RefusedSocketOs : SocketOs {
    int wsaStartup(uint16_t) override {
        refuse("WSAStartup (refused: CXSocket::initialize 0x100e7e10)");
        return -1;
    }
    std::optional<std::string> gethostname(int32_t) override {
        refuse("gethostname (refused: CXSocket::initialize 0x100e7e10)");
        return std::nullopt;
    }
    const void* gethostbyname(const std::string&) override {
        refuse("gethostbyname (refused: CXSocket::initialize 0x100e7e10)");
        return nullptr;
    }
    int32_t send(intptr_t, const std::string&) override {
        refuse("send (refused: CXSocket::send 0x100e86b0)");
        return -1;
    }
};
}  // namespace

SocketOs& refusedSocketOs() {
    static RefusedSocketOs o;
    return o;
}

std::string& XSocket::hostname() {
    static std::string h;
    return h;
}

const void*& XSocket::hostInfo() {
    static const void* p = nullptr;
    return p;
}

bool XSocket::send(const std::string& msg, SocketOs& os) const {
    int32_t n = (int32_t)msg.size();
    return os.send(handle, msg) == n;
}

void XSocket::initialize(SocketOs& os) {
    os.wsaStartup(2);
    std::optional<std::string> h = os.gethostname(0x100);
    if (!h) {
        if (strictMode()) strictCrash("CXSocket::initialize 0x100e7e10 (the stack bytes gethostname left)");
        h = "";
    }
    hostname() = *h;
    hostInfo() = os.gethostbyname(hostname());
}

}
