#pragma once
// ric's network classes (RiC-Patched/PIKLIB8.dll, read with rea ghidra: the rc job server's decompiles and
// listings, the two DirectPlay message handlers read instruction by instruction with inspect_native_instruction).
// ric has no CMC_NetPeer and no winsock: CMC_NetServer and CMC_NetClient are CMC_Objects with a
// second base (CNetServerListener / CNetClientListener, 3 slots each) over a CNetworkServer (0x24 bytes) or
// CNetworkClient (0x78) that talk DirectPlay 8 through ole32. the messages have no length header: the buffer is the
// type dword and the payload at +4
//
// reach: CMC_Application::initialize 0x1003f010 makes a NETSERVER (CMC_NetServer(window, app) 0x100819f0, xref
// 0x1003f061) in every ric game, and its dtor runs when the application goes; nothing of it calls DirectPlay. no
// ric script names NETSERVER or NETCLIENT (census_ric.json), so no runner method runs: the rest
// is unreachable in ric. CMC_NetClient(window, app) 0x100801f0 is made only by CMC_Scene::loadCnv 0x10094050 for an
// archive object of type 0x7dc (xref 0x100948f6); the (CMElement*, CMC_Scene*) ctors 0x100802c0 / 0x10081b40 have
// no reference but the export table (0x10121a28 / 0x10121a3c)
//
// riu (RiU-piklib71/PIKLIB71.dll, read with rea ghidra through the u7 job server) has the same classes over smaller
// layouts and reads the same as ric but where a member below says "riu": CNetworkClient::getPlayerName 0x10084450,
// onHostResponse 0x10084740, disconnect 0x10084700 (and the dtor 0x100843f0 / onHostClosed 0x10084840 through it),
// CNetworkServer::stop 0x10084e20. riu also has a CMC_NetPeer of its own (net_riu.cpp). unreachable in riu: no riu
// script has a NETSERVER, NETCLIENT or NETPEER, and riu's CMC_Application makes none
//
// every DirectPlay and COM call goes through DPlayOs, refused by default: strictCrash under BLOOMOO_STRICT=1, else
// the call's failure (a null object, E_FAIL). the dll looks at no result but GetClientInfo's, so a refused
// CoCreateInstance leaves a null interface the next line calls through: the dll crashes there, the port stops
// strictly or leaves the function (the guard)
#include "objects/net.h"
#include "script/value.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::objects {
class Object;
class Container;
struct NetOwn;
}

namespace bloomoo::objects::netric {

using script::Value;

// a DirectPlay / COM object: the handle the interface gave, 0 for none
using Com = intptr_t;

// the class ids CoCreateInstance is asked for (the CLSID / IID pairs at 0x1010fe20 / 0x1010fe00 server, 0x1010fe30 /
// 0x1010fe10 client, 0x1010fde0 / 0x1010fdd0 the client's second object, 0x1010fe50 / 0x1010fe40 address)
enum class Clsid { Server, Client, ClientAux, Address };

// DPN_MSGID_* the two handlers tell apart
constexpr uint32_t kCreatePlayer = 0xffff0007, kDestroyPlayer = 0xffff0009, kEnumHostsResponse = 0xffff000b,
                   kReceive = 0xffff0011, kTerminateSession = 0xffff0016;
// GetClientInfo's answer when the buffer is too small (onCreatePlayer 0x100c0bb8: cmp against -0x7fea7be0)
constexpr int32_t kBufferTooSmall = (int32_t)0x80158420u;

class ServerHandler;
class ClientHandler;

struct DPlayOs {
    virtual ~DPlayOs() = default;
    // ole32: CoInitializeEx(0, 0); CoCreateInstance(clsid, 0, CLSCTX 1 (0x17 for the addresses), iid, &out)
    virtual int32_t coInitializeEx() = 0;
    virtual Com coCreateInstance(Clsid c) = 0;
    // IUnknown::Release (+8)
    virtual void release(Com o) = 0;
    // IDirectPlay8Server: Initialize (+0xc) (0, the handler 0x100c0750, 1); Host (+0x34) (the application desc
    // with guid adf9493e-4f15-6ac8-8d01-8b163200b966 and "PIKLIBSESS", the address, 1, 0, 0, 0, 0); GetClientInfo
    // (+0x24) (id, buffer or 0, &size, 0); SendTo (+0x38) (id, {length, buffer}, 1, 0, 0, &handle, 0x28); Close
    // (+0x5c) (0)
    virtual int32_t serverInitialize(Com s, ServerHandler* h) = 0;
    virtual int32_t serverHost(Com s, Com address, const std::string& session) = 0;
    // the info's name already as the ansi bytes WideCharToMultiByte(0, 0, name, -1, buf, 0xff) gives; no name (a
    // null pwszName) leaves `name` empty and hasName false
    virtual int32_t serverGetClientInfo(Com s, uint32_t id, bool withBuffer, uint32_t& size, std::string& name,
                                        bool& hasName) = 0;
    virtual int32_t serverSendTo(Com s, uint32_t id, const std::string& data) = 0;
    virtual int32_t serverClose(Com s) = 0;
    // IDirectPlay8Client: Initialize (+0xc) (0, the handler 0x100bfb70, 0); EnumHosts (+0x14) (the application desc
    // +0x28, the host address, the device address, 0, 0, -1, 0, -1, 0, &+0x24, 0); Connect (+0x1c) (+0x28, +0x14,
    // +0x18, 0, 0, 0, 0, 0, &+0x24, 0); Send (+0x20) ({length, buffer}, 1, 0, 0, &handle, 0x28); SetClientInfo (+0x2c)
    // (the player info with the name); Close (+0x38) (0)
    virtual int32_t clientInitialize(Com c, ClientHandler* h) = 0;
    virtual int32_t clientEnumHosts(Com c, Com host, Com device) = 0;
    virtual int32_t clientConnect(Com c, Com host, Com device) = 0;
    virtual int32_t clientSend(Com c, const std::string& data) = 0;
    virtual int32_t clientSetClientInfo(Com c, const std::string& name) = 0;
    virtual int32_t clientClose(Com c) = 0;
    // the client's second object (+0x20): Initialize (+0xc) (0, the `return 0` stub 0x100466c0, &a dword, 0), its
    // +0x24 (0) when it goes
    virtual int32_t auxInitialize(Com a) = 0;
    virtual int32_t auxClose(Com a) = 0;
    // IDirectPlay8Address: SetSP (+0x34) (CLSID_DP8SP_TCPIP 0x1010fdf0); AddComponent (+0x48) (L"port", &0x1235, 4,
    // DPNA_DATATYPE_DWORD 2); Duplicate (+0x14); GetURLA (+0x28)
    virtual int32_t addressSetSpTcpip(Com a) = 0;
    virtual int32_t addressAddPort(Com a, uint32_t port) = 0;
    virtual Com addressDuplicate(Com a) = 0;
    virtual std::string addressGetUrl(Com a) = 0;
};
DPlayOs& refusedDPlayOs();
// the one the classes below use (refused unless a test sets its own)
DPlayOs*& dplayOs();

// ---- the messages ---------------------------------------------------------------------------------------------

// CNetMessage: +4 type, +8 length, +0xc the buffer (new[] of the length), CNetVariableMessage / CNetBehaviourMessage
// +0x10 the value offset. a ctor that leaves a field is marked so: a read of it is a read of what the heap had
struct Message {
    int32_t type = 0;
    bool lengthSet = false;
    int32_t length = 0;
    bool hasBuffer = false;  // +0xc set to a buffer (not 0)
    std::string buffer;
    bool valueOffsetSet = false;
    int32_t valueOffset = 0;
};
// CNetMessage(int) 0x100812e0: +4 the type, +0xc 0 (+8 left)
Message netMessage(int32_t type);
// CNetMessage(int, int, char*) 0x10081300: +4, +8 the length, +0xc a copy of that many bytes
Message netMessage(int32_t type, const std::string& raw);
// CNetCmdMessage() 0x10081400: type 1, +0xc 0 (+8 left)
Message cmdMessage();
// CNetCmdMessage(int, char*) 0x10081420: type 1 and the bytes
Message cmdMessageRaw(const std::string& raw);
// CNetCmdMessage(CXString) 0x10081470: type 1, length the text's + 5, the buffer the dword 1 and the text with its NUL
Message cmdMessageOf(const std::string& command);
// CNetVariableMessage() 0x100815c0: type 1 (not 2), +0xc 0, +0x10 0 (+8 left)
Message variableMessage();
// CNetVariableMessage(int, char*) 0x100815e0: type 2, the bytes, +0x10 0
Message variableMessageRaw(const std::string& raw);
// CNetVariableMessage(CMC_Variable*) 0x10081630 (the same code inlined in both sendVar): type 2, length vt 0xc0
// (getBufferLen) + 5 + the name's, the buffer the dword 2, the name with its NUL, then vt 0xc4 (netstore) at +0x10 =
// the name's length + 5. false for an object that is no variable (the vt calls land elsewhere)
bool variableMessageOf(Object& var, Message& out);
// CNetBehaviourMessage() 0x100817f0: type 1 (not 3), +0xc 0, +0x10 0 (+8 left)
Message behaviourMessage();
// CNetBehaviourMessage(int, char*) 0x10081810: type 3, the bytes, +0x10 0
Message behaviourMessageRaw(const std::string& raw);
// CNetBehaviourMessage(CMC_Behaviour*) 0x10081860: type 3, length the code's + 5, the dword 3 and the code; +0x10 left
Message behaviourMessageOf(const std::string& code);
// getCode / getCommand / getVariableName 0x10081920 (one body): the text at +0xc + 4, read to its NUL
std::string code(const Message& m);
// CNetVariableMessage::getVariableType 0x10081760: the dword at +0xc + +0x10
int32_t variableType(const Message& m);
// getVariable 0x10081770: CMC_VariableFactory::netrestore 0x100b3bc0 at +0xc + +0x10 (one of the pools' variables
// restored from there; false for an unknown type id, which the dll calls through null)
bool variable(const Message& m, Value& out);

// ---- CNetPlayerInfo -------------------------------------------------------------------------------------------

// 0x24 bytes: +0x10 the DPNID, +0x14 the name
struct PlayerInfo {
    uint32_t id = 0;
    std::string name;
    // CNetPlayerInfo(id, info) 0x100bfa60: the name WideCharToMultiByte'd into a 0x100 stack buffer when the info's
    // pwszName is set; without one the buffer is what the stack held (strict stop, the guard "")
    PlayerInfo(uint32_t id_, bool hasName, const std::string& ansi);
    PlayerInfo(const PlayerInfo&) = default;
    // getPlayerID 0x10001b10 (+0x10)
    uint32_t getPlayerID() const { return id; }
};

// ---- the listeners --------------------------------------------------------------------------------------------

// CNetServerListener (ctor 0x1003fb60, its three slots the `ret 4` stub 0x10089500 until an override)
class ServerListener {
public:
    virtual ~ServerListener() = default;
    virtual void onNewPlayer(PlayerInfo*) {}
    virtual void onDestroyPlayer(PlayerInfo*) {}
    virtual void onMessage(Message*) {}
};
// CNetClientListener (ctor 0x1003fb40: onConnected 0x1001c400, onConnectionClosed 0x1004ca10, onMessage 0x10089500,
// stubs)
class ClientListener {
public:
    virtual ~ClientListener() = default;
    virtual void onConnected(const std::string&) {}
    virtual void onConnectionClosed() {}
    virtual void onMessage(Message*) {}
};

// ---- CNetworkServer -------------------------------------------------------------------------------------------

// the DirectPlay message the server's handler gets: +4 the DPNID, +8 the player context
struct PlayerMsg {
    uint32_t id = 0;
    PlayerInfo* context = nullptr;
};

class NetworkServer;
// the handler 0x100c0750 (no Ghidra function there; read instruction by instruction): the pInstance static
// (0x10320490), CREATE_PLAYER -> onCreatePlayer, DESTROY_PLAYER -> onDestroyPlayer, every other id nothing; 0. no
// RECEIVE case: what clients send is never heard
class ServerHandler {
public:
    int32_t handle(uint32_t msgId, PlayerMsg* msg);
};

class NetworkServer {
public:
    // CNetworkServer(CWindow*) 0x100c0790: +4 / +0xc bytes 0, +8 0, +0x10 the window, +0x14 0, +0x20 0, pInstance =
    // this, +0x18 a CXVector(0x65, 0.75), +0x1c a CXArray(0x65, 0.75)
    explicit NetworkServer(void* window);
    // ~CNetworkServer 0x100c0850: stop, then +0x18 and +0x1c deleted
    ~NetworkServer();
    static NetworkServer*& pInstance();

    // start 0x100c09a0: once (+0x20): CoInitializeEx, CoCreateInstance the server into +0x14, Initialize with the
    // handler, an address (SP TCPIP, port 0x1235), Host with "PIKLIBSESS" (MultiByteToWideChar into 0x104 wide
    // chars), the address released, +0x20 = 1
    void start();
    // stop 0x100c0b20: +0x20 = 0; every player deleted; with a server: Close(0), Release, +0x14 = 0; then +0x18's
    // removeAll (vt 0x50)
    void stop();
    // find(CXString) 0x100c08c0: the first player of that name, else null
    PlayerInfo* find(const std::string& name);
    // send(CXString, CNetMessage*) 0x100c0d50: an empty name to every player (DPNID 0), else find's (0 when none);
    // SendTo through +0x14 with no null test (a server never started: strict stop, the guard nothing)
    void send(const std::string& name, const Message& m);
    // getLatestPlayer 0x100c0d30: the last of +0x18, null when it is empty
    PlayerInfo* getLatestPlayer();
    // onCreatePlayer(void*) 0x100c0b80: GetClientInfo(id, 0, &size); anything but the too small answer does
    // nothing. else a zeroed buffer of size (dwSize 0x18), GetClientInfo again, a CNetPlayerInfo of it added to
    // +0x18 and put in the message's context (+8), the buffer deleted, onNewPlayer to every listener
    void onCreatePlayer(PlayerMsg& msg);
    // onDestroyPlayer(void*) 0x100c0c90: with a context: over a copy of +0x18 (vt 0x18), each entry that is the
    // context is removed (vt 0x40), told to every listener (slot 1), deleted; the copy deleted
    void onDestroyPlayer(PlayerMsg& msg);
    // addNotifier 0x100c0980 (+0x1c's vt 0x2c add), removeNotifier 0x100c0990 (vt 0x40 remove)
    void addNotifier(ServerListener* l) { notifiers.push_back(l); }
    void removeNotifier(ServerListener* l);
    bool isStarted() const { return started; }

    // riu's stop 0x10084e20: Close and Release leave +0x10 as it was, so a second stop (the dtor's after STOP)
    // calls through the released server: strict stop, the guard nothing
    void stopRiu();

    bool riu = false;                     // riu's code paths
    bool serverReleased = false;          // riu: +0x10 released and kept
    void* window = nullptr;               // +0x10
    Com server = 0;                       // +0x14
    std::vector<PlayerInfo*> players;     // +0x18
    std::vector<ServerListener*> notifiers;  // +0x1c
    bool started = false;                 // +0x20
    ServerHandler handler;
};

// ---- CNetworkClient -------------------------------------------------------------------------------------------

// the client handler's messages: ENUM_HOSTS_RESPONSE (+4 the sender's address, +8 the device's), RECEIVE (+0xc the
// data, +0x10 its size)
struct ClientMsg {
    Com sender = 0, device = 0;
    std::string data;
};

class NetworkClient;
// the handler 0x100bfb70 (no Ghidra function there; read instruction by instruction): the pInstance static
// (0x1032048c); ENUM_HOSTS_RESPONSE -> onHostResponse, RECEIVE -> onReceived, TERMINATE_SESSION -> onHostClosed's
// body inlined; 0
class ClientHandler {
public:
    int32_t handle(uint32_t msgId, ClientMsg* msg);
};

class NetworkClient {
public:
    // CNetworkClient(CWindow*) 0x100bfc30: +4 / +0xc bytes 0, +8 0, +0x10 the window, +0x14 / +0x18 / +0x1c / +0x20 /
    // +0x24 0, +0x70 / +0x71 0, pInstance = this, +0x74 a CXArray(0x65, 0.75)
    explicit NetworkClient(void* window);
    // ~CNetworkClient 0x100bfcd0: disconnect's body, then +0x74 deleted
    ~NetworkClient();
    static NetworkClient*& pInstance();

    // connect 0x100bffa0: when neither connecting (+0x71) nor connected (+0x70): +0x71 = 1, CoInitializeEx, the
    // client into +0x1c and the second object into +0x20, both Initialized, a device address (SP TCPIP) and a host
    // address (SP TCPIP, port 0x1235), the application desc at +0x28 (0x48 bytes, the guid), EnumHosts, both addresses
    // released. the answer comes back on the handler
    void connect();
    // disconnect 0x100c0150: +0x1c Close(0), Release, 0; +0x20 its +0x24 (0), Release, 0; +0x70 = 0 (+0x71 stays)
    void disconnect();
    // onHostResponse 0x100c0190: Duplicate the sender's address into +0x14 and the device's into +0x18;
    // SetClientInfo with getPlayerName; Connect; GetURLA of +0x14 into a stack buffer; +0x71 = 0, +0x70 = 1;
    // onConnected(getHostName(the url)) to every listener
    void onHostResponse(ClientMsg& msg);
    // onReceived 0x100c0390: the data's first dword 1 a CNetCmdMessage, 2 a CNetVariableMessage, 3 a
    // CNetBehaviourMessage of the bytes (their +0x10 0), any other type none (ebx 0); onMessage of it to every
    // listener (slot 2), then it is deleted (the listing; Ghidra's decompile nulls it before the loop)
    void onReceived(ClientMsg& msg);
    // onHostClosed 0x100c0320: disconnect's body, +0x70 = 0, onConnectionClosed to every listener
    void onHostClosed();
    // send(CNetMessage*) 0x100c0540: Send of {+8, +0xc} through +0x1c, no null test (not connected: strict stop, the
    // guard nothing)
    void send(const Message& m);
    // getPlayerName 0x100bfd60: "SUPERUSER", or with a window its config's [PLAYER] NAME, as it is (an empty one too)
    std::string getPlayerName();
    // getHostName(char*) 0x100c0590: the url from indexOf("host") + 9 ("hostname=" past), cut before a ';'
    static std::string getHostName(const char* url);
    // getInstance 0x100c0580: the static
    static NetworkClient* getInstance() { return pInstance(); }
    // isConnecting 0x1003f9e0: +0x71
    bool isConnecting() const { return connecting; }
    bool isConnected() const { return connected; }
    void addNotifier(ClientListener* l) { notifiers.push_back(l); }  // 0x100bff80
    void removeNotifier(ClientListener* l);                           // 0x100bff90

    // riu's getPlayerName 0x10084450: the window's (+0xc) +0x30's +0x18 config, GetString("PLAYER", "NAME") as it
    // is; no "SUPERUSER" and no test of the window (none: +0x30 of null)
    std::string getPlayerNameRiu();
    // riu's onHostResponse 0x10084740: the two Duplicates, SetClientInfo (DPNOP_SYNC 0x80000000), Connect (flag 1,
    // DPNCONNECT_SYNC), +0x6d = 0, +0x6c = 1, onConnected (slot 0, no argument) to every listener: no GetURLA and no
    // host name
    void onHostResponseRiu(ClientMsg& msg);
    // riu's disconnect 0x10084700: Close / Release of +0x18 and the second object +0x1c as ric's, but neither is set
    // to 0; +0x6c = 0. a second one (DISCONNECT, then the dtor 0x100843f0 or onHostClosed 0x10084840, which both
    // call it) calls through the released objects: strict stop, the guard nothing
    void disconnectRiu();

    bool riu = false;                         // riu's code paths
    bool clientReleased = false, auxReleased = false;  // riu: released and kept
    void* window = nullptr;                   // +0x10
    Com host = 0, device = 0;                 // +0x14, +0x18
    Com client = 0, aux = 0;                  // +0x1c, +0x20
    bool connected = false;                   // +0x70
    bool connecting = false;                  // +0x71
    std::vector<ClientListener*> notifiers;   // +0x74
    ClientHandler handler;
    // the [PLAYER] NAME lookup getPlayerName makes (the window's config); null: no window
    std::string (*config)(const std::string& section, const std::string& key) = nullptr;

private:
    void closeAll();
};

// ---- CMC_NetServer / CMC_NetClient of ric ---------------------------------------------------------------------

// what objects::NetServer / NetClient hold for ric (+0x48 the listener side, +0x4c the application, +0x50 the
// network object; CMC_NetServer +0x54 the destroyed player's name)
class ServerRic : public NetOwn, public ServerListener {
public:
    // CMC_NetServer(CWindow*, CMC_Application*) 0x100819f0: "NETSERVER", +0x4c the application, +0x54 "", a new
    // CNetworkServer(window) into +0x50 with this as its notifier, initializeBehaviours(null, null)
    ServerRic(Object& self, void* window);
    // ~CMC_NetServer 0x10081ca0: +0x50 deleted
    ~ServerRic() override;
    // CMC_NetServer_Runner::run 0x100825b0 (ids from prepareMthHashSet 0x10082690): 1 START, 2 STOP, 3
    // GETLATESTPLAYERNAME, 4 ISSTARTED, 5 SENDCMD, 6 GETDESTROYEDNAME; START / STOP / SENDCMD give null. false: not
    // one of them (CMC_Runner::run)
    bool call(const std::string& m, script::Args& a, Value& out) override;
    // getBehavioursList 0x10081d20
    std::vector<std::string> signals() const override { return {"ONNEWPLAYER", "ONDESTROYPLAYER", "ONCOMMAND"}; }
    // sendCmd(CXString, CXString) 0x10081f40: a CNetCmdMessage(command) sent to the name, deleted
    void sendCmd(const std::string& target, const std::string& command);
    // sendVar(CMC_Variable*) 0x10082060: the variable's message sent to every player ("")
    void sendVar(Object& var);
    // getDestroyedName 0x1003fdb0 (+0x54)
    std::string getDestroyedName() const { return destroyedName; }
    bool open() const override { return server && server->isStarted(); }
    std::string* kept() override { return &destroyedName; }
    void onNewPlayer(PlayerInfo* p) override;      // 0x100821e0: ONNEWPLAYER (vt 0x84)
    void onDestroyPlayer(PlayerInfo* p) override;  // 0x10082290: +0x54 = its name, ONDESTROYPLAYER
    void onMessage(Message* m) override;           // 0x10082390

    Object& self;
    NetworkServer* server = nullptr;  // +0x50
    std::string destroyedName;        // +0x54
};

class ClientRic : public NetOwn, public ClientListener {
public:
    // CMC_NetClient(CWindow*, CMC_Application*) 0x100801f0: "NETCLIENT", +0x4c the application, a new
    // CNetworkClient(window) into +0x50 with this as its notifier, initializeBehaviours(null, null)
    ClientRic(Object& self, void* window);
    // ~CMC_NetClient 0x100803a0: +0x50 deleted
    ~ClientRic() override;
    // CMC_NetClient_Runner::run 0x10080c70 (prepareMthHashSet 0x10080d30): 1 CONNECT, 2 DISCONNECT, 3 ISCONNECTING,
    // 4 ISCONNECTED, 5 SENDCMD. ISCONNECTING and ISCONNECTED make their CMC_Bool and give null (esi 0 at 0x10080cc1 /
    // 0x10080cde): every result is null
    bool call(const std::string& m, script::Args& a, Value& out) override;
    // getBehavioursList 0x10080410 = riwc 0x10087530
    std::vector<std::string> signals() const override { return {"ONCONNECTED", "ONCOMMAND", "ONCONNECTIONCLOSED"}; }
    // sendCmd(CXString) 0x10080730: a CNetCmdMessage(command) sent, deleted
    void sendCmd(const std::string& command);
    // sendVar(CMC_Variable*) 0x10080830
    void sendVar(Object& var);
    bool open() const override { return client && (client->isConnected() || client->isConnecting()); }
    void onConnected(const std::string& host) override;  // 0x10080650: ONCONNECTED (the host unused)
    void onConnectionClosed() override;                  // 0x100809a0: ONCONNECTIONCLOSED
    void onMessage(Message* m) override;                 // 0x10080a50, the server's 0x10082390 code

    Object& self;
    NetworkClient* client = nullptr;  // +0x50
};

// CMC_NetServer::onMessage 0x10082390 / CMC_NetClient::onMessage 0x10080a50 (the same code): the message's +4
// decides. 1: onSignal("ONCOMMAND^" + getCode) (vt 0x84). 2: getObject(+0x3c, the name at +4); found:
// CMC_VariableFactory::netrestore(+0xc + +0x10), the object's vt 0xb4 (CMC_Variable::onNetChange 0x100ae450) with
// it, then flush(it, false) back to its pool. 3: a CMC_Behaviour(+0x3c, "temp", getCode) whose vt 0x8c runs it with
// this object, then deleted. a null message reads +4 of null: strict stop, the guard nothing
void onMessageRic(Object& self, Message* m);
// CMC_Variable::onNetChange 0x100ae450: ONNETCHANGE (vt 0x84) when the flag [5] is set, then set (vt 0x8c): no +0x4d
// cleared around it (riwc 0x100b6b60, N 0x1009a390 do), so the change signals fire as for any set
void onNetChangeRic(Object& var, const Value& v);

// GameProfile::netServerOwn / netClientOwn of ric
std::unique_ptr<NetOwn> makeServerRic(Object& self, void* window);
std::unique_ptr<NetOwn> makeClientRic(Object& self, void* window);
// the same of riu (net_riu.cpp): ric's objects with their network object's riu flag set. CMC_NetServer 0x1005c230 /
// CMC_NetClient 0x1005ab50 read the same as ric's (layout only)
std::unique_ptr<NetOwn> makeServerRiu(Object& self, void* window);
std::unique_ptr<NetOwn> makeClientRiu(Object& self, void* window);

}
