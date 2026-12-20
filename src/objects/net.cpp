#include "objects/net.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/scene.h"
#include "gfx/wrap32.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/netio.h"
#include "objects/variable.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <chrono>
#include <cstring>

namespace bloomoo::objects {

using namespace script;

// ---- CNetMessage layouts ------------------------------------------------------------

namespace net {
static void put32(std::string& s, uint32_t v) {
    for (int i = 0; i < 4; i++) s += (char)(v >> (8 * i) & 0xff);
}
static uint32_t get32(const std::string& s, size_t o) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)(uint8_t)(o + i < s.size() ? s[o + i] : 0) << (8 * i);
    return v;
}
static void setLen(std::string& s) {
    uint32_t n = (uint32_t)s.size();
    for (int i = 0; i < 4; i++) s[4 + i] = (char)(n >> (8 * i) & 0xff);
}

int type(const std::string& buf) { return (int)get32(buf, 0); }

Message::Message(int socket, const std::string& raw) : handle(socket) {
    typeSet = true;
    type_ = (int32_t)get32(raw, 0);
    uint32_t n = get32(raw, 4);
    if (raw.size() < 8 || n > raw.size()) {
        if (strictMode()) strictCrash("CNetMessage(socket, buffer) N 0x10071080 (memcpy past the buffer)");
        buf = raw;
        buf.resize(n, '\0');
        return;
    }
    buf = raw.substr(0, n);
}

int32_t Message::getType() const {
    if (!typeSet) {
        if (strictMode()) strictCrash("CNetMessage::getType N 0x100712a0 (+4 never written)");
        return 0;
    }
    return type_;
}

static void needBlock(const Message& m, size_t end, const char* fn) {
    if (end > m.buf.size() && strictMode()) strictCrash(fn);
}

std::string textAt8(const Message& m) {
    needBlock(m, 9, "CNetMessage text at +8 (the block is shorter)");
    if (m.buf.size() > 8 && m.buf.find('\0', 8) == std::string::npos && strictMode())
        strictCrash("CNetMessage text at +8 (no NUL in the block)");
    return cstr(m.buf, 8);
}

int32_t variableType(const Message& m, size_t off) {
    needBlock(m, off + 4, "CNetVariableMessage::getVariableType N 0x10071ad0 (past the block)");
    return (int32_t)get32(m.buf, off);
}

bool variable(const Message& m, size_t off, Value& out) { return netrestore(m.buf, off, out); }

std::vector<std::string> cmdParams(const Message& m) {
    std::string cmd;
    std::vector<std::string> params;
    cmdParts(m.buf, cmd, params);
    return params;
}

int32_t pingTime(const Message& m) {
    needBlock(m, 0xc, "CNetPingMessage::getTime N 0x10072360 (past the block)");
    return (int32_t)get32(m.buf, 8);
}
// CNetPingMessage::isResponse 0x100070bd: the int at 0xc
int pingFlag(const std::string& buf) { return (int)get32(buf, 0xc); }

std::string header(int t) {
    std::string s;
    put32(s, (uint32_t)t);
    put32(s, 8);
    return s;
}

std::string stringMessage(int t, const std::string& v) {
    std::string s = header(t);
    s += v;
    s += '\0';
    setLen(s);
    return s;
}

std::string cmdMessage(const std::string& cmd, const std::vector<std::string>& params) {
    std::string s = header(Cmd);
    s += cmd;
    s += '\0';
    for (auto& p : params) {
        s += p;
        s += '\0';
    }
    setLen(s);
    return s;
}

// CMC_Integer::netstore 0x100039ef (type 1, int), CMC_String 0x10003698 (2, text and 0),
// CMC_Bool 0x100076e4 (3, one byte), CMC_Double 0x10002941 (4, eight bytes)
std::string variableMessage(const std::string& name, const Value& v) {
    std::string s = header(Variable);
    s += name;
    s += '\0';
    s += Variable::netstoreOf(v);
    setLen(s);
    return s;
}

std::string pingMessage(int32_t time) {
    std::string s(0x400, '\0');
    std::string h = header(Ping);
    s.replace(0, 8, h);
    s[4] = 0x00, s[5] = 0x04;  // length 0x400
    for (int i = 0; i < 4; i++) s[8 + i] = (char)((uint32_t)time >> (8 * i) & 0xff);
    return s;
}

std::string fileResponseMessage(int32_t flags, int32_t id, int32_t a, int32_t b) {
    std::string s;
    put32(s, FileResponse);
    put32(s, 0x18);
    put32(s, (uint32_t)flags);
    put32(s, (uint32_t)id);
    put32(s, (uint32_t)a);
    put32(s, (uint32_t)b);
    return s;
}

std::string fileDataMessage(int32_t flags, int32_t id, int32_t zero, int32_t offset, int32_t n, const char* data) {
    std::string s;
    put32(s, FileData);
    put32(s, (uint32_t)(n + 0x1c));
    put32(s, (uint32_t)flags);
    put32(s, (uint32_t)id);
    put32(s, (uint32_t)zero);
    put32(s, (uint32_t)offset);
    put32(s, (uint32_t)n);
    if (n > 0) s.append(data, (size_t)n);
    return s;
}

// the length is the three CXStrings' +4 + 0x13; the texts are strcpy'd at 0x10, 0x11 + a's +4 and
// 0x12 + a's and b's +4 (the port's texts have no padding: +4 is their size)
std::string fileRequestMessage(int32_t id, const std::string& a, const std::string& b, const std::string& c) {
    std::string s;
    put32(s, FileRequest);
    put32(s, (uint32_t)(a.size() + b.size() + c.size() + 0x13));
    put32(s, (uint32_t)id);
    put32(s, 0xffffffffu);
    for (const std::string* t : {&a, &b, &c}) {
        s += *t;
        s += '\0';
    }
    return s;
}

std::string cstr(const std::string& buf, size_t off) {
    if (off >= buf.size()) return "";
    size_t e = buf.find('\0', off);
    return buf.substr(off, e == std::string::npos ? std::string::npos : e - off);
}

void cmdParts(const std::string& buf, std::string& cmd, std::vector<std::string>& params) {
    cmd = cstr(buf, 8);
    params.clear();
    size_t len = get32(buf, 4), off = cmd.size() + 9;
    // parameters only when something follows the command, one per zero-terminated string
    while (off < len && off < buf.size()) {
        std::string p = cstr(buf, off);
        params.push_back(p);
        off += p.size() + 1;
    }
}

size_t variableOffset(const std::string& buf) { return cstr(buf, 4).size() + 9; }

bool netrestore(const std::string& buf, size_t off, Value& out) { return netrestoreValue(buf, off, out); }

void MessageStack::push(const char* p, size_t n) { data_.append(p, n); }

bool MessageStack::get(std::string& msg) {
    if (data_.empty() || !(8 < data_.size())) return false;
    int32_t len = (int32_t)get32(data_, 4);
    if (!(len <= (int32_t)data_.size())) return false;
    if (len < 8) {
        // a length under the header copies too little and never shrinks the buffer: the
        // dll's receive loop spins on it
        if (strictMode()) {
            for (;;) {
            }
        }
        data_.clear();
        return false;
    }
    msg = data_.substr(0, (size_t)len);
    data_.erase(0, (size_t)len);
    return true;
}

bool isIpAddr(const std::string& s) {
    int n = 0;
    // imul, add, shl 8: 32 bit (0x100e7f65)
    int32_t sum = 0, w = 1;
    for (auto& t : tokenize(s, ".")) {
        sum = wrap32::add32(sum, wrap32::mul32(toNumber(t), w));
        w = (int32_t)((uint32_t)w << 8);
        n++;
    }
    return n == 4 && sum != 0;
}
}

// ---- CMC_NetPeer --------------------------------------------------------------------

// CMC_NetPeer ctor 0x10007329: +0x4c socket 0, +0x50 application, +0x54 latest text "";
// handlers from no definition (initializeBehaviours(null, null))
NetPeer::NetPeer(Container* c, std::string name, int type) : Object(c, std::move(name), type) {
    // ric's CMC_NetServer / CMC_NetClient are no CMC_NetPeer: no queue, nothing ticked (net_ric_riu.h)
    if (engine::game().netServerOwn) return;
    if (auto* en = container_ ? container_->engine() : nullptr) {
        en->input().addPoller(this);
        registered_ = true;
    }
}

NetPeer::~NetPeer() {
    if (registered_)
        if (auto* en = container_ ? container_->engine() : nullptr) en->input().removePoller(this);
}

std::string NetPeer::playerName() {
    std::string n = iniGet("PLAYER", "NAME");
    if (n.empty()) n = netio::hostName();
    return n;
}

// (+0x50 application)->vtable 0xcc twice: the current scene of the current episode
Container* NetPeer::target() const {
    Container* c = container_;
    while (c && c->parent()) c = c->parent();
    if (auto* app = dynamic_cast<engine::SceneBase*>(c))
        if (app->current && app->current->current) return app->current->current;
    return container_;
}

void NetPeer::addMessage(Raw m) {
    std::lock_guard<std::mutex> g(qlock_);
    queue_.push_back(std::move(m));
}

void NetPeer::flushSignals(bool fire) {
    std::vector<Raw> q;
    {
        std::lock_guard<std::mutex> g(qlock_);
        q.swap(queue_);
    }
    if (!fire) return;
    for (auto& m : q) process(m);
}

void NetPeer::process(const Raw& m) {
    if (net::type(m.buf) == net::Ping && net::pingFlag(m.buf) != 1) {
        // a ping that is not a response goes back as one on its socket (flag at 0xc)
        std::string r = m.buf;
        if (r.size() >= 0x10) r[0xc] = 1, r[0xd] = r[0xe] = r[0xf] = 0;
        netio::sendAll(m.fd, r);
    }
    onMessage(m);
}

void NetPeer::onMessage(const Raw& m) {
    Container* c = target();
    switch (net::type(m.buf)) {
    case net::Cmd: {
        // ONCOMMAND^<command> with the parameters (onSignal vtable 0x90)
        std::string cmd;
        std::vector<std::string> params;
        net::cmdParts(m.buf, cmd, params);
        onSignal("ONCOMMAND^" + cmd, params);
        break;
    }
    case net::Variable:
        // getObject(name), then CMC_Variable::onNetChange 0x10001dc0 (N 0x1009a390) with the
        // restored value: ONNETCHANGE first, then set (vt 0xa0, its change signals) with +0x4d off
        if (Object* o = c ? c->getObject(net::cstr(m.buf, 8)) : nullptr) {
            Value v;
            // an unknown type id calls through a null variable (netrestoreValue stops in strict)
            if (!net::netrestore(m.buf, net::variableOffset(m.buf), v)) break;
            auto* var = dynamic_cast<Variable*>(o);
            if (!var) {
                if (strictMode()) strictCrash("CMC_NetPeer::onMessage 0x100e56c0");
                break;
            }
            var->onNetChange(v);
        }
        break;
    case net::BehaviourCode: {
        // a "temp" behaviour of the code in the scene: init, run(this, none, false), deleted
        Behaviour b(c, "temp", net::cstr(m.buf, 8));
        b.init();
        b.run(this, nullptr, false);
        break;
    }
    case net::Text:
        latestText = "Received text message: '" + net::cstr(m.buf, 8) + "' from " + m.sender + ".\n";
        onSignal("ONTEXT");
        break;
    default:
        break;
    }
}

// CMC_NetPeer_Runner::run 0x10004237
Value NetPeer::call(Ctx& ctx, const std::string& m, script::Args& a) {
    Container* cont = ctx.cont ? ctx.cont : container_;
    // one argument: the object, to everyone; otherwise target name, then the object
    auto split = [&](const char* fn, std::string& who, std::string& what) {
        if (a.empty()) {
            if (strictMode()) strictCrash(fn);
            return false;
        }
        if (a.size() == 1) what = a[0].toStr();
        else who = a[0].toStr(), what = a[1].toStr();
        return true;
    };
    if (m == "SENDCMD") {
        // sendCmd 0x10002ca7: the command, then a CXArray of the other arguments when there
        // are any; always to everyone
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_NetPeer_Runner::sendCmd 0x100e5d20");
            return {};
        }
        std::vector<std::string> p;
        for (size_t i = 1; i < a.size(); i++) p.push_back(a[i].toStr());
        sendCmd("", a[0].toStr(), p);
        return {};
    }
    if (m == "SENDVARIABLE" || m == "SENDBEHAVIOUR") {
        // sendVariable 0x100044c1 / sendBehaviour 0x10002a2c: nothing for a missing object
        std::string who, what;
        bool var = m == "SENDVARIABLE";
        if (!split(var ? "CMC_NetPeer_Runner::sendVariable 0x100e5ee0" : "CMC_NetPeer_Runner::sendBehaviour 0x100e61a0",
                   who, what))
            return {};
        Object* o = cont ? cont->getObject(what) : nullptr;
        if (!o) return {};
        if (var) sendVar(who, o);
        else if (auto* b = dynamic_cast<Behaviour*>(o)) sendBehaviour(who, b);
        else if (strictMode()) strictCrash("CNetBehaviourMessage 0x10071d70");
        return {};
    }
    if (m == "SENDTEXT") {
        std::string who, what;
        if (split("CMC_NetPeer_Runner::sendText 0x100e6060", who, what)) sendText(who, what);
        return {};
    }
    if (m == "GETLATESTTEXT") return Value::ofStr(latestText);  // 0x10006f00
    return Object::call(ctx, m, a);
}

// ---- CMC_NetServer / CNetworkServer -------------------------------------------------

// CNetPlayerInfo 0x10001a96: socket, name and address (both the address at first), its own
// receiver thread
struct NetServer::Player {
    int fd = -1;
    std::string name, ip;
    // CNetPlayerInfo::getHandle N 0x10074440 / W 0x100748d0 (+0x10, the socket) and getIPAddress N
    // 0x10074450 / W 0x100748e0 (a copy of +0x24). unreachable in RiKN/RiKwA: each body's only
    // reference is its stub, whose only one is the export table
    int getHandle() const { return fd; }
    std::string getIPAddress() const { return ip; }
    std::thread thread;
    net::MessageStack stack;
    ~Player() {
        netio::shutdownSocket(fd);
        if (thread.joinable()) thread.join();
        netio::closeSocket(fd);
    }
};

NetServer::NetServer(Container* c) : NetPeer(c, "NETSERVER", TNetServer) {
    if (auto make = engine::game().netServerOwn) ric = make(*this, c ? c->engine() : nullptr);
}

NetServer::~NetServer() {
    if (ric) {
        // ~CMC_NetServer 0x10081ca0: the CNetworkServer deleted (its dtor stops it)
        ric.reset();
        return;
    }
    stop();
}

void NetServer::start() {
    if (started) return;
    // CXSocket(window): socket(AF_INET, SOCK_STREAM); start(port, 5) 0x1000700e: bind to the
    // host's own address (host_info of gethostbyname(hostname)), listen with the port as
    // backlog, then the accept thread 0x100e87d0. none of the results is looked at
    listener_ = netio::socketTcp();
    netio::bindIp(listener_, netio::hostIp(), port);
    netio::listenFd(listener_, port);
    if (listener_ >= 0) {
        acceptStop_ = false;
        acceptThread_ = std::thread([this] { acceptLoop(); });
    }
    started = true;
}

void NetServer::acceptLoop() {
    // accept until the socket goes; CNetworkServer::onConnected 0x1000191a for each
    while (!acceptStop_) {
        std::string ip;
        int c = netio::acceptWait(listener_, 50, ip);
        if (c == -2) break;
        if (c < 0) continue;
        auto p = std::make_shared<Player>();
        p->fd = c;
        p->name = p->ip = ip;  // CXSocket::toIP 0x10004160
        std::lock_guard<std::mutex> g(plock_);
        players_.push_back(p);
        Player* raw = p.get();  // owned by the lists; the thread is joined before it goes
        p->thread = std::thread([this, raw] { receiveLoop(raw); });
    }
}

// 0x100e6aa0: while the server runs, receive, name each message after the player, queue it,
// then Sleep(100)
void NetServer::receiveLoop(Player* pl) {
    char buf[0x400];
    while (started) {
        long n = netio::recvWait(pl->fd, buf, sizeof buf, 100);
        if (n == -2) continue;
        if (n > 0) {
            pl->stack.push(buf, (size_t)n);
            std::string msg;
            while (pl->stack.get(msg)) {
                std::string sender;
                {
                    std::lock_guard<std::mutex> g(plock_);
                    sender = pl->name;
                }
                addMessage({msg, sender, pl->fd});
            }
        }
        // Sleep(100); a closed socket keeps returning at once, as in the dll
        for (int i = 0; i < 10 && started; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void NetServer::stop() {
    std::vector<std::shared_ptr<Player>> ps;
    {
        std::lock_guard<std::mutex> g(plock_);
        ps.swap(players_);
        for (auto& d : dropped_) ps.push_back(d);
        dropped_.clear();
    }
    // a bye (CNetMessage type 4) to each player, then the players go
    for (auto& p : ps) netio::sendAll(p->fd, net::header(net::Bye));
    started = false;
    ps.clear();
    acceptStop_ = true;
    netio::shutdownSocket(listener_);
    if (acceptThread_.joinable()) acceptThread_.join();
    netio::closeSocket(listener_);
    listener_ = -1;
}

int NetServer::playersNo() {
    std::lock_guard<std::mutex> g(plock_);
    return (int)players_.size();
}

std::string NetServer::playerName(int i, bool& ok) {
    std::lock_guard<std::mutex> g(plock_);
    ok = i >= 0 && i < (int)players_.size();
    return ok ? players_[(size_t)i]->name : "";
}

NetServer::Player* NetServer::getPlayer(int i) {
    std::lock_guard<std::mutex> g(plock_);
    if (i < 0 || i >= (int)players_.size()) {
        if (strictMode()) strictCrash("CNetworkServer::getPlayer N 0x100e78a0 (outside the players)");
        return nullptr;
    }
    return players_[(size_t)i].get();
}

std::vector<NetServer::Player*> NetServer::getClients() {
    std::lock_guard<std::mutex> g(plock_);
    std::vector<Player*> v;
    for (auto& p : players_) v.push_back(p.get());
    return v;
}

// CNetworkServer::find 0x100012b2: the first player of that name (case sensitive)
std::shared_ptr<NetServer::Player> NetServer::find(const std::string& name) {
    std::lock_guard<std::mutex> g(plock_);
    for (auto& p : players_)
        if (p->name == name) return p;
    return nullptr;
}

// CNetworkServer::send 0x100065d2
bool NetServer::send(const std::string& name, const std::string& buf) {
    auto p = find(name);
    return p && netio::sendAll(p->fd, buf);
}

// sendCmd 0x1000548e / sendVar 0x10007b49: everyone through CNetworkServer::send by name;
// a target is looked up and sent the same way
void NetServer::sendCmd(const std::string& target, const std::string& cmd, const std::vector<std::string>& params) {
    std::string buf = net::cmdMessage(cmd, params);
    if (target.empty()) {
        std::vector<std::string> names;
        {
            std::lock_guard<std::mutex> g(plock_);
            for (auto& p : players_) names.push_back(p->name);
        }
        for (auto& n : names) send(n, buf);
    } else if (find(target)) {
        send(target, buf);
    }
}

void NetServer::sendVar(const std::string& target, Object* var) {
    std::string buf = net::variableMessage(var->name(), var->value());
    if (target.empty()) {
        std::vector<std::string> names;
        {
            std::lock_guard<std::mutex> g(plock_);
            for (auto& p : players_) names.push_back(p->name);
        }
        for (auto& n : names) send(n, buf);
    } else if (find(target)) {
        send(target, buf);
    }
}

// sendText 0x1000448f / sendBehaviour 0x100012f3: everyone straight on each player's socket,
// a target through find
void NetServer::sendText(const std::string& target, const std::string& text) {
    std::string buf = net::stringMessage(net::Text, text);
    if (target.empty()) {
        std::lock_guard<std::mutex> g(plock_);
        for (auto& p : players_) netio::sendAll(p->fd, buf);
    } else if (auto p = find(target)) {
        netio::sendAll(p->fd, buf);
    }
}

void NetServer::sendBehaviour(const std::string& target, Behaviour* b) {
    std::string buf = net::stringMessage(net::BehaviourCode, b->code());
    if (target.empty()) {
        std::lock_guard<std::mutex> g(plock_);
        for (auto& p : players_) netio::sendAll(p->fd, buf);
    } else if (auto p = find(target)) {
        netio::sendAll(p->fd, buf);
    }
}

void NetServer::onMessage(const Raw& m) {
    int t = net::type(m.buf);
    if (t != net::Bye && t != net::Hello) {
        NetPeer::onMessage(m);
        return;
    }
    if (t == net::Bye) {
        // removePlayer 0x10005146: off the list (the object and its thread stay), then
        // onDestroyPlayer 0x100016f9
        if (auto p = find(m.sender)) {
            {
                std::lock_guard<std::mutex> g(plock_);
                for (size_t i = 0; i < players_.size(); i++)
                    if (players_[i] == p) {
                        players_.erase(players_.begin() + (long)i);
                        break;
                    }
                dropped_.push_back(p);
            }
            onSignal("ONDESTROYPLAYER");
        }
    }
    // both then look the sender up again: a hello names the player and newPlayer 0x10005727
    // -> onNewPlayer 0x100030f8 keeps the name and raises ONNEWPLAYER
    if (auto p = find(m.sender)) {
        std::string n = net::cstr(m.buf, 8);
        {
            std::lock_guard<std::mutex> g(plock_);
            p->name = n;
        }
        loggedPlayerName = n;
        onSignal("ONNEWPLAYER");
    }
}

// CMC_NetServer_Runner::run 0x10006a14
Value NetServer::call(Ctx& ctx, const std::string& m, script::Args& a) {
    if (ric) {
        // CMC_NetServer_Runner::run 0x100825b0, else CMC_Runner::run (no CMC_NetPeer_Runner in ric)
        Value out;
        if (ric->call(m, a, out)) return out;
        return Object::call(ctx, m, a);
    }
    if (m == "START") {
        start();
        return {};
    }
    if (m == "STOP") {
        stop();
        return {};
    }
    if (m == "ISSTARTED") return Value::ofBool(started);                    // isStarted 0x100020c7
    if (m == "GETLOGGEDPLAYERNAME") return Value::ofStr(loggedPlayerName);  // 0x1000229d
    if (m == "GETPLAYERSNO") return Value::ofInt(playersNo());              // 0x100024d7
    if (m == "GETPLAYERNAME") {
        // getPlayerName 0x10001f87: CNetworkServer::getPlayer 0x10004b29 reads the list unchecked
        bool ok = false;
        std::string n = playerName(a.empty() ? -1 : a[0].toInt(), ok);
        if (!ok && strictMode()) strictCrash("CMC_NetServer_Runner::getPlayerName 0x10075650");
        return Value::ofStr(n);
    }
    return NetPeer::call(ctx, m, a);
}

// ---- CMC_NetClient / CNetworkClient -------------------------------------------------

NetClient::NetClient(Container* c) : NetPeer(c, "NETCLIENT", TNetClient) {
    if (auto make = engine::game().netClientOwn) {
        ric = make(*this, c ? c->engine() : nullptr);
        return;
    }
    pInstance() = this;
}

NetClient::NetClient(const std::string&, bool queueOff_) : NetPeer(nullptr, "", TNetClient) {
    queueOff = queueOff_;
    pInstance() = this;
}

NetClient*& NetClient::pInstance() {
    static NetClient* p = nullptr;
    return p;
}

bool NetPeer::peerSend(const std::string& msg, SocketOs& os) {
    if (!socket14) {
        if (strictMode()) strictCrash("CNetworkPeer::send 0x100e7620 (vt 0x3c of a null +0x14)");
        return false;
    }
    return socket14->send(msg, os);
}

NetClient::~NetClient() {
    if (ric) {
        // ~CMC_NetClient 0x100803a0: the CNetworkClient deleted
        ric.reset();
        return;
    }
    disconnect(true);
}

int& NetClient::receiverSleepMs() {
    static int ms = 1000;
    return ms;
}

bool NetClient::connect(const std::string& h) {
    if (!connected) {
        // CXSocket::connect 0x10003d4b: a dotted address as it is, a name resolved; nothing
        // without an address
        fd_ = netio::socketTcp();
        std::string ip = net::isIpAddr(h) ? h : netio::resolveIp(h);
        bool ok = !ip.empty() && netio::connectIp(fd_, ip, port);
        connected = ok;
        if (!ok) {
            netio::closeSocket(fd_);
            fd_ = -1;
        } else {
            host = h;
            // start_receiver 0x10005461, then a hello with the player name
            stop_ = false;
            thread_ = std::thread([this] { receiveLoop(); });
            netio::sendAll(fd_, net::stringMessage(net::Hello, playerName()));
        }
    }
    return connected;
}

// 0x100e6d30: while connected, receive, name each message after the host, queue it, then
// Sleep(1000)
void NetClient::receiveLoop() {
    net::MessageStack stack;
    char buf[0x400];
    while (connected && !stop_) {
        long n = netio::recvWait(fd_, buf, sizeof buf, 50);
        if (n == -2) continue;
        if (n > 0) {
            stack.push(buf, (size_t)n);
            std::string msg;
            while (stack.get(msg)) addMessage({msg, host, fd_});
        }
        // riwc's receiver 0x100c8d70 has no Sleep: straight back to the next receive (netClientNoSleep)
        if (engine::game().netClientNoSleep) continue;
        std::unique_lock<std::mutex> l(slock_);
        wake_.wait_for(l, std::chrono::milliseconds(receiverSleepMs()), [this] { return stop_.load(); });
    }
}

void NetClient::disconnect(bool bye) {
    if (connected) {
        // stop_receiver 0x1000799b, a bye, the socket deleted
        {
            std::lock_guard<std::mutex> l(slock_);
            stop_ = true;
        }
        wake_.notify_all();
        netio::shutdownSocket(fd_);
        if (thread_.joinable()) thread_.join();
        if (bye) netio::sendAll(fd_, net::header(net::Bye));
        netio::closeSocket(fd_);
        fd_ = -1;
        host.clear();
        connected = false;
    }
}

// CMC_NetClient::sendCmd 0x1000204a and friends test CMC_NetPeer+0x4c, the socket the ctor
// copied from CNetworkClient+0x14 before any connect made one: always 0, nothing is sent
void NetClient::sendCmd(const std::string&, const std::string& cmd, const std::vector<std::string>& params) {
    if (peerSocket_) netio::sendAll(fd_, net::cmdMessage(cmd, params));
}

void NetClient::sendVar(const std::string&, Object* var) {
    if (peerSocket_) netio::sendAll(fd_, net::variableMessage(var->name(), var->value()));
}

void NetClient::sendText(const std::string&, const std::string& text) {
    if (peerSocket_) netio::sendAll(fd_, net::stringMessage(net::Text, text));
}

void NetClient::sendBehaviour(const std::string&, Behaviour* b) {
    if (peerSocket_) netio::sendAll(fd_, net::stringMessage(net::BehaviourCode, b->code()));
}

// CMC_NetClient_Runner::run 0x100046f6
Value NetClient::call(Ctx& ctx, const std::string& m, script::Args& a) {
    if (ric) {
        // CMC_NetClient_Runner::run 0x10080c70, else CMC_Runner::run
        Value out;
        if (ric->call(m, a, out)) return out;
        return Object::call(ctx, m, a);
    }
    if (m == "CONNECT") {
        // connect 0x10004ad4 -> CNetworkClient::connect(host, 0x1235)
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_NetClient_Runner::connect 0x10073a40");
            return {};
        }
        connect(a[0].toStr());
        return {};
    }
    if (m == "DISCONNECT") {
        disconnect(true);
        return {};
    }
    if (m == "ISCONNECTED") return Value::ofBool(connected);  // 0x1000560f
    return NetPeer::call(ctx, m, a);
}

}
