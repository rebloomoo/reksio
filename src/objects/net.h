#pragma once
// NETPEER / NETSERVER / NETCLIENT: CMC_NetPeer and its two kinds over CNetworkServer /
// CNetworkClient and CXSocket (tcp port 0x1235). the dll's cnv factory has no entry for
// them: they come only out of saved scene archives (CMC_Scene::loadCnv 0x10002c93, types
// 0x7db / 0x7dc). the wire format is the dll's CNetMessage layout
#include "engine/input.h"
#include "engine/xvalues.h"
#include "objects/object.h"
#include "objects/xsocket.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace bloomoo::objects {

class Behaviour;

// a game whose network classes are its own (ric: objects/net_ric_riu.cpp, made through GameProfile::netServerOwn /
// netClientOwn): its runner and its getBehavioursList; the socket code of NetServer / NetClient does not run
struct NetOwn {
    virtual ~NetOwn() = default;
    // the runner's method: false for a name it has not (CMC_Runner::run then)
    virtual bool call(const std::string& m, script::Args& a, Value& out) = 0;
    virtual std::vector<std::string> signals() const = 0;
    // for a save state (net_state.cpp): whether a session is open (a started server, a connected client), and the
    // one text it keeps (the server's last destroyed player's name)
    virtual bool open() const { return false; }
    virtual std::string* kept() { return nullptr; }
};

namespace net {
// CNetMessage buffers: u32 type, u32 length of the whole buffer, then the payload
enum Type { Cmd = 1, Variable = 2, BehaviourCode = 3, Bye = 4, Text = 5, Ping = 6, Hello = 7,
            FileRequest = 8, FileResponse = 9, FileData = 10 };
int type(const std::string& buf);
int pingFlag(const std::string& buf);
// CNetMessage(socket, type) 0x10002536: the 8 byte header alone
std::string header(int type);
// CNetTextMessage 0x10004f16 / CNetHelloMessage 0x10006f1e / CNetBehaviourMessage
// 0x10003fdf: the header and one zero-terminated string
std::string stringMessage(int type, const std::string& s);
// CNetCmdMessage(socket, cmd, params) 0x10006dd9: command and parameters, each zero-terminated
std::string cmdMessage(const std::string& cmd, const std::vector<std::string>& params);
// CNetVariableMessage(socket, var) 0x100034e0: the name, then the variable's netstore
std::string variableMessage(const std::string& name, const Value& v);
// CNetPingMessage(socket, time) 0x100041b0: 0x400 bytes, time at 8, response flag at 0xc
std::string pingMessage(int32_t time);
// CNetFileResponseMessage(socket, flags, id, size, size) N 0x10072bb0 / W 0x10073040: 0x18
// bytes, the header (9, 0x18) and the four values
std::string fileResponseMessage(int32_t flags, int32_t id, int32_t a, int32_t b);
// CNetFileDataMessage(socket, flags, id, zero, offset, n, data) N 0x10072e50 / W 0x100732e0:
// n + 0x1c bytes, the header (10, n + 0x1c), flags, id, zero, offset, n, then n bytes of data
std::string fileDataMessage(int32_t flags, int32_t id, int32_t zero, int32_t offset, int32_t n, const char* data);
// CNetFileRequestMessage(socket, id, a, b, c) N 0x10072730 / W 0x10072bc0: the three lengths + 0x13
// bytes, the header (8, that), id, -1, then a, b and c each with its NUL
std::string fileRequestMessage(int32_t id, const std::string& a, const std::string& b, const std::string& c);
// the zero-terminated string at off, cut at the end of the buffer
std::string cstr(const std::string& buf, size_t off);
// CNetCmdMessage(name, raw) 0x10005768: the command at 8, parameters after it
void cmdParts(const std::string& buf, std::string& cmd, std::vector<std::string>& params);
// CNetVariableMessage(name, raw) 0x10005655: the value offset is strlen(buf + 4) + 9 (the
// scan starts on the length field, so only one letter names decode where they were stored)
size_t variableOffset(const std::string& buf);
// CMC_VariableFactory::netrestore 0x10004a16 at off: false for an unknown type id
bool netrestore(const std::string& buf, size_t off, Value& out);

// CMessageStack 0x10004d86: bytes come in with push 0x100027d9, whole messages leave with
// get 0x10003d19 (more than 8 bytes buffered and the length field reached)
class MessageStack {
public:
    void push(const char* p, size_t n);
    bool get(std::string& msg);
    size_t size() const { return data_.size(); }

private:
    std::string data_;
};

// CXSocket::isIpaddr 0x10002fea: four '.' tokens whose atoi sum (byte weighted) is not 0
bool isIpAddr(const std::string& s);

// CNetMessage as an object: the dll's export-only accessors of the message family, which the
// port's net code does not use (it keeps the bare buffers above). unreachable in RiKN/RiKwA: each
// body's only reference is its stub, whose only one is the export table
struct Message {
    bool typeSet = false;  // +4 is written by the (socket, buffer) ctor and the subclasses' ctors
    int32_t type_ = 0;     // +4
    std::string buf;       // +0xc, its length +8
    int handle = 0;        // +0x10, the socket
    std::string sender;    // +0x14
    // CNetMessage(socket) N 0x10070f50 / W 0x100713e0: +8 0, +0xc 0, +0x10 the socket, +0x14 "";
    // +4 left as the heap had it
    explicit Message(int socket) : handle(socket) {}
    // CNetMessage(socket, buffer) N 0x10071080 / W 0x10071510: +4 the buffer's dword 0, +8 its
    // dword 4, +0xc a new[] of that length with the bytes memcpy'd (a length past the buffer reads
    // on: strictCrash, the guard pads with 0)
    Message(int socket, const std::string& raw);
    // getHandle N 0x10071260 / W 0x100716f0 (+0x10), getType N 0x100712a0 / W 0x10071730 (+4: on a
    // message only the socket ctor made, the heap's dword: strictCrash, the guard 0), getBufferLen
    // N 0x100712b0 / W 0x10071740 (+8), getBuffer N 0x100712c0 / W 0x10071750 (+0xc)
    int getHandle() const { return handle; }
    int32_t getType() const;
    int32_t getBufferLen() const { return (int32_t)buf.size(); }
    const std::string& getBuffer() const { return buf; }
    // setSender(CXString) N 0x100711e0 / W 0x10071670: +0x14 = the text
    void setSender(const std::string& s) { sender = s; }
};
// the text at +0xc + 8, read up to its NUL (none in the block: the read goes on, strictCrash, the
// guard stops at the end): CNetVariableMessage::getVariableName N 0x10071ac0 / W 0x10071f50,
// CNetBehaviourMessage::getCode N 0x10071e90 / W 0x10072320, CNetTextMessage::getText N 0x10072110
// / W 0x100725a0, CNetHelloMessage::getName N 0x100725e0 / W 0x10072a70
std::string textAt8(const Message& m);
// CNetVariableMessage::getVariableType N 0x10071ad0 / W 0x10071f60: the dword at +0xc + +0x24 (the
// value offset the ctor keeps, `variableOffset`); getVariable N 0x10071ae0 / W 0x10071f70:
// netrestore N 0x10004a16 at that offset, null (false) for an unknown type id
int32_t variableType(const Message& m, size_t valueOffset);
bool variable(const Message& m, size_t valueOffset, Value& out);
// CNetCmdMessage::getParams N 0x10071780 / W 0x10071c10: +0x34, the parameters the (name, raw)
// ctor split off (`cmdParts`)
std::vector<std::string> cmdParams(const Message& m);
// CNetPingMessage::getTime N 0x10072360 / W 0x100727f0: the dword at +0xc + 8
int32_t pingTime(const Message& m);
}

class NetPeer : public Object, public engine::Poller {
public:
    NetPeer(Container* c, std::string name, int type);
    ~NetPeer() override;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // CMC_NetPeer vtable 0xa0..0xac, target "" = everyone
    virtual void sendCmd(const std::string& target, const std::string& cmd, const std::vector<std::string>& params) = 0;
    virtual void sendVar(const std::string& target, Object* var) = 0;
    virtual void sendText(const std::string& target, const std::string& text) = 0;
    virtual void sendBehaviour(const std::string& target, Behaviour* b) = 0;

    // a received CNetMessage: its buffer, the sender the receiver gave it, its socket
    struct Raw {
        std::string buf, sender;
        int fd = -1;
    };
    // CNetMessageProcessor::process 0x10005c45: pings answered, then the listener
    void process(const Raw& m);
    // CMC_NetPeer::onMessage 0x10006663
    virtual void onMessage(const Raw& m);
    // CNetworkPeer::addMessage 0x100036fc (from the receiver threads)
    void addMessage(Raw m);

    std::string latestText;  // +0x54
    // CNetworkClient::getPlayerName 0x100020f9: [PLAYER] NAME of the config, else the host name
    static std::string playerName();

    // CNetworkPeer::tick 0x10007482 has no caller in the dll (the host ticks it through
    // getServerIfc / getClientIfc); it runs here with the frame's pollers
    void tick() override {}
    void flushSignals(bool fire) override;

    // CNetworkPeer+0x20, the ctor's second argument: false for both (CNetworkServer(window, false)
    // at N 0x1007475e, CNetworkClient(this, true, false)). isQueneActive N 0x100209f0 / W
    // 0x10020d40: +0x20 == 0. unreachable in RiKN/RiKwA: the body's only reference is its stub,
    // whose only one is the export table
    bool queueOff = false;
    bool isQueneActive() const { return !queueOff; }

    // CNetworkPeer+0x18, the notifier CXArray(0x65, 0.75) of the ctor N 0x100e7420. getNotifiers N
    // 0x10020a10 / W 0x10020d60: +0x18; removeNotifier(n) N 0x100e7610 / W 0x100e7690: a tail jump
    // into +0x18's vt 0x40 (CXArray::remove). unreachable in RiKN/RiKwA: each body's only
    // reference is its stub, whose only one is the export table
    engine::XArraySlots notifiers{0x65, 0.75f};
    engine::XArraySlots* getNotifiers() { return &notifiers; }
    void removeNotifier(void* n) { notifiers.remove(n); }
    // CNetworkPeer+0x14, the CXSocket (0 from the ctor until start / connect make one). the port's
    // live sockets are the subclasses' bare handles; this object is only what send goes through
    XSocket* socket14 = nullptr;
    // send(CNetMessage*) N 0x100e7620 / W 0x100e76a0: a tail jump into +0x14's vt 0x3c
    // (CXSocket::send); a null +0x14 is a call through null: strictCrash, the guard false.
    // unreachable in RiKN/RiKwA, as above
    bool peerSend(const std::string& msg, SocketOs& os = refusedSocketOs());

protected:
    template <class T>
    friend struct engine::state::StateIo;
    Container* target() const;
    std::mutex qlock_;
    std::vector<Raw> queue_;
    bool registered_ = false;
};

class NetServer : public NetPeer {
public:
    // ctor 0x10001514: type 0x7db, its CNetworkServer 0x100079eb
    explicit NetServer(Container* c);
    ~NetServer() override;
    // getBehavioursList 0x1000650a
    // ric: getBehavioursList 0x10081d20 (no ONTEXT)
    std::vector<std::string> signalNames() const override {
        if (ric) return ric->signals();
        return {"ONNEWPLAYER", "ONDESTROYPLAYER", "ONCOMMAND", "ONTEXT"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // ric (GameProfile::netDirectPlay): CMC_NetServer(CWindow*, CMC_Application*) 0x100819f0, its CNetworkServer
    // over DirectPlay 8 and the runner 0x100825b0 (objects/net_ric_riu.cpp); none of the socket code below runs
    std::unique_ptr<NetOwn> ric;

    void start();  // CNetworkServer::start 0x1000429b
    void stop();   // CNetworkServer::stop 0x10007801
    std::atomic<bool> started{false};  // CNetworkServer+0x28
    std::string loggedPlayerName;      // +0x6c
    int port = 0x1235;

    struct Player;  // CNetPlayerInfo
    int playersNo();
    std::string playerName(int i, bool& ok);

    // the dll's export-only CMC_NetServer and CNetworkServer accessors (the port folds the
    // CNetworkServer into this object): CMC_NetServer::start N 0x10074960 / W 0x10074df0
    // (CNetworkServer::start(+0x68, 0x1235)), stop N 0x10074980 / W 0x10074e10 (stop(true): the
    // bye to each player, `stop`), getPlayersNo N 0x10074990 / W 0x10074e20, getPlayer N
    // 0x100749a0 / W 0x10074e30 (+0x24's slot, no bounds test: outside strictCrash, the guard
    // null), getServerIfc N 0x10021010 / W 0x10021360 (+0x68: this object), CNetworkServer::
    // getClients N 0x10036a00 / W 0x10036e50 (+0x24) and isStarted N 0x10036a10 / W 0x10036e60
    // (+0x28). W the same masked. unreachable in RiKN/RiKwA: each body's only reference is its
    // stub, whose only one is the export table
    void cmcStart() {
        port = 0x1235;
        start();
    }
    void cmcStop() { stop(); }
    int getPlayersNo() { return playersNo(); }
    Player* getPlayer(int i);
    NetServer* getServerIfc() { return this; }
    // CNetworkPeer::getHandle N 0x10020a00 / W 0x10020d50: +0x14, the server's listening socket
    int getHandle() const { return listener_; }
    std::vector<Player*> getClients();
    bool isStarted() const { return started; }

    void sendCmd(const std::string& target, const std::string& cmd, const std::vector<std::string>& params) override;
    void sendVar(const std::string& target, Object* var) override;
    void sendText(const std::string& target, const std::string& text) override;
    void sendBehaviour(const std::string& target, Behaviour* b) override;
    // CMC_NetServer::onMessage 0x10001e2e
    void onMessage(const Raw& m) override;

private:
    std::shared_ptr<Player> find(const std::string& name);
    bool send(const std::string& name, const std::string& buf);
    void acceptLoop();
    void receiveLoop(Player* p);
    std::mutex plock_;
    std::vector<std::shared_ptr<Player>> players_;   // CNetworkServer+0x24
    std::vector<std::shared_ptr<Player>> dropped_;   // removePlayer leaves them running
    int listener_ = -1;
    std::thread acceptThread_;
    std::atomic<bool> acceptStop_{false};
};

class NetClient : public NetPeer {
public:
    // ctor 0x100046ce: type 0x7dc, its CNetworkClient(this, true, false) 0x10004269
    explicit NetClient(Container* c);
    // CNetworkClient(CXString, bool) N 0x100e6f30 / W 0x100e6fb0: CNetworkPeer(null window, the
    // bool), +0x24 "", +0x34 0, pInstance = this, the CXString freed unread. the port has no
    // CMC_NetClient around it: a client with no container. unreachable in RiKN/RiKwA: no
    // reference but the export table
    NetClient(const std::string& unused, bool queueOff_);
    // CNetworkClient::pInstance (N 0x1024b270): set by this ctor and by CNetworkClient(window, true,
    // ...) N 0x100e6ed0, the one the NetClient(Container*) ctor stands for; never cleared (the dtor
    // N 0x100e7210 leaves it). getInstance N 0x100e70b0 / W 0x100e7130 returns it
    static NetClient*& pInstance();
    static NetClient* getInstance() { return pInstance(); }
    ~NetClient() override;
    // getBehavioursList 0x10001ff5
    std::vector<std::string> signalNames() const override {
        if (ric) return ric->signals();
        return {"ONCONNECTED", "ONCOMMAND", "ONCONNECTIONCLOSED"};
    }
    // ric (GameProfile::netDirectPlay): CMC_NetClient(CWindow*, CMC_Application*) 0x100801f0, its CNetworkClient
    // over DirectPlay 8 and the runner 0x10080c70 (objects/net_ric_riu.cpp); none of the socket code below runs
    std::unique_ptr<NetOwn> ric;
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    bool connect(const std::string& host);  // CNetworkClient::connect 0x1000446c
    // CMC_NetClient::disconnect N 0x100733f0 / W 0x10073880 (CNetworkClient::disconnect(+100,
    // true)), isConnected N 0x10020d70 / W 0x100210c0 and CNetworkClient::isConnected N 0x10020ba0 /
    // W 0x10020ef0 (+0x34), getClientIfc N 0x10020d60 / W 0x100210b0 (+100: this object). W the same
    // masked. unreachable in RiKN/RiKwA: each body's only reference is its stub, whose only one is
    // the export table
    void cmcDisconnect() { disconnect(true); }
    bool isConnected() const { return connected; }
    NetClient* getClientIfc() { return this; }
    // CNetworkPeer::getHandle N 0x10020a00 / W 0x10020d50: +0x14, the client's socket
    int getHandle() const { return fd_; }
    void disconnect(bool bye);              // CNetworkClient::disconnect 0x10005a74
    std::atomic<bool> connected{false};     // CNetworkClient+0x34
    std::string host;                       // +0x24
    int port = 0x1235;
    // the receiver sleeps this long after each receive (Sleep(1000) in 0x100e6d30)
    static int& receiverSleepMs();

    void sendCmd(const std::string& target, const std::string& cmd, const std::vector<std::string>& params) override;
    void sendVar(const std::string& target, Object* var) override;
    void sendText(const std::string& target, const std::string& text) override;
    void sendBehaviour(const std::string& target, Behaviour* b) override;

private:
    void receiveLoop();
    int fd_ = -1;            // CNetworkClient+0x14
    int peerSocket_ = 0;     // CMC_NetPeer+0x4c: copied in the ctor, before any socket exists
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::mutex slock_;
    std::condition_variable wake_;
};

}
