// ric's CNetworkServer / CNetworkClient over DirectPlay 8, the messages and the CMC_NetServer / CMC_NetClient side
// (RiC-Patched/PIKLIB8.dll, read with rea ghidra: decompiles and listings of the rc job server). see net_ric_riu.h
#include "objects/net_ric_riu.h"

#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/variable.h"
#include "script/xstring.h"

#include <algorithm>

namespace bloomoo::objects::netric {

namespace {

void refuse(const char* what) {
    if (strictMode()) strictCrash(what);
}

constexpr int32_t kFail = (int32_t)0x80004005u;  // E_FAIL

struct RefusedDPlayOs : DPlayOs {
    int32_t coInitializeEx() override {
        refuse("CoInitializeEx (refused: ole32 under CNetworkServer::start 0x100c09a0 / CNetworkClient::connect 0x100bffa0)");
        return kFail;
    }
    Com coCreateInstance(Clsid) override {
        refuse("CoCreateInstance (refused: no DirectPlay 8 here)");
        return 0;
    }
    void release(Com) override { refuse("IUnknown::Release (refused: no DirectPlay 8 here)"); }
    int32_t serverInitialize(Com, ServerHandler*) override { return no("IDirectPlay8Server::Initialize"); }
    int32_t serverHost(Com, Com, const std::string&) override { return no("IDirectPlay8Server::Host"); }
    int32_t serverGetClientInfo(Com, uint32_t, bool, uint32_t&, std::string&, bool& has) override {
        has = false;
        return no("IDirectPlay8Server::GetClientInfo");
    }
    int32_t serverSendTo(Com, uint32_t, const std::string&) override { return no("IDirectPlay8Server::SendTo"); }
    int32_t serverClose(Com) override { return no("IDirectPlay8Server::Close"); }
    int32_t clientInitialize(Com, ClientHandler*) override { return no("IDirectPlay8Client::Initialize"); }
    int32_t clientEnumHosts(Com, Com, Com) override { return no("IDirectPlay8Client::EnumHosts"); }
    int32_t clientConnect(Com, Com, Com) override { return no("IDirectPlay8Client::Connect"); }
    int32_t clientSend(Com, const std::string&) override { return no("IDirectPlay8Client::Send"); }
    int32_t clientSetClientInfo(Com, const std::string&) override { return no("IDirectPlay8Client::SetClientInfo"); }
    int32_t clientClose(Com) override { return no("IDirectPlay8Client::Close"); }
    int32_t auxInitialize(Com) override { return no("the client's second DirectPlay object: Initialize"); }
    int32_t auxClose(Com) override { return no("the client's second DirectPlay object: +0x24"); }
    int32_t addressSetSpTcpip(Com) override { return no("IDirectPlay8Address::SetSP"); }
    int32_t addressAddPort(Com, uint32_t) override { return no("IDirectPlay8Address::AddComponent"); }
    Com addressDuplicate(Com) override {
        no("IDirectPlay8Address::Duplicate");
        return 0;
    }
    std::string addressGetUrl(Com) override {
        no("IDirectPlay8Address::GetURLA");
        return "";
    }
    static int32_t no(const char* what) {
        if (strictMode()) strictCrash(what);
        return kFail;
    }
};

// the dll calls through the interface pointer with no test: a null one is where it crashes
bool live(Com o, const char* where) {
    if (o) return true;
    if (strictMode()) strictCrash(where);
    return false;
}

void put32(std::string& s, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++) s[at + i] = (char)(v >> (8 * i) & 0xff);
}
uint32_t get32(const std::string& s, size_t at) {
    uint32_t v = 0;
    for (int i = 0; i < 4 && at + i < s.size(); i++) v |= (uint32_t)(uint8_t)s[at + i] << (8 * i);
    return v;
}

// the dword type and a text with its NUL: CNetCmdMessage(CXString) 0x10081470 and CNetBehaviourMessage(behaviour)
// 0x10081860. the length is the text's + 5
Message typedText(int32_t type, const std::string& text) {
    Message m;
    m.type = type;
    m.lengthSet = true;
    m.length = (int32_t)text.size() + 5;
    m.hasBuffer = true;
    m.buffer.assign((size_t)m.length, '\0');
    put32(m.buffer, 0, (uint32_t)type);
    std::copy(text.begin(), text.end(), m.buffer.begin() + 4);
    return m;
}

// CMC_String::getValue 0x1007b360 (ICF'd as CMC_Keyboard::getLatestKey): the CXString at +0x54 of what
// getParameter (vt 0x40) gave. a parameter that is no string is read there as one (strict stop, the guard its text)
std::string stringParameter(const script::Args& a, size_t i, const char* fn) {
    if (i >= a.size()) {
        if (strictMode()) strictCrash(fn);
        return "";
    }
    const Value v = a[i];
    if (v.type != script::VType::Str && strictMode()) strictCrash(fn);
    return v.toStr();
}

}

DPlayOs& refusedDPlayOs() {
    static RefusedDPlayOs os;
    return os;
}

DPlayOs*& dplayOs() {
    static DPlayOs* os = &refusedDPlayOs();
    return os;
}

// ---- the messages ---------------------------------------------------------------------------------------------

Message netMessage(int32_t type) {
    Message m;
    m.type = type;
    return m;
}

Message netMessage(int32_t type, const std::string& raw) {
    Message m;
    m.type = type;
    m.lengthSet = true;
    m.length = (int32_t)raw.size();
    m.hasBuffer = true;
    m.buffer = raw;
    return m;
}

Message cmdMessage() { return netMessage(1); }

Message cmdMessageRaw(const std::string& raw) { return netMessage(1, raw); }

Message cmdMessageOf(const std::string& command) { return typedText(1, command); }

Message variableMessage() {
    Message m = netMessage(1);
    m.valueOffsetSet = true;
    return m;
}

Message variableMessageRaw(const std::string& raw) {
    Message m = netMessage(2, raw);
    m.valueOffsetSet = true;
    return m;
}

bool variableMessageOf(Object& o, Message& m) {
    auto* var = dynamic_cast<Variable*>(&o);
    if (!var) {
        // vt 0xc0 / 0xc4 of an object that is no variable are its own slots
        if (strictMode()) strictCrash("CNetVariableMessage(CMC_Variable*) 0x10081630 (vt 0xc0 of no variable)");
        return false;
    }
    const std::string& name = o.name();
    const std::string store = var->netstore();
    m = Message{};
    m.type = 2;
    m.lengthSet = true;
    m.length = (int32_t)(var->bufferLen() + 5 + name.size());
    m.hasBuffer = true;
    m.buffer.assign((size_t)m.length, '\0');
    put32(m.buffer, 0, 2);
    std::copy(name.begin(), name.end(), m.buffer.begin() + 4);
    m.valueOffsetSet = true;
    m.valueOffset = (int32_t)name.size() + 5;
    for (size_t i = 0; i < store.size() && (size_t)m.valueOffset + i < m.buffer.size(); i++)
        m.buffer[(size_t)m.valueOffset + i] = store[i];
    return true;
}

Message behaviourMessage() {
    Message m = netMessage(1);
    m.valueOffsetSet = true;
    return m;
}

Message behaviourMessageRaw(const std::string& raw) {
    Message m = netMessage(3, raw);
    m.valueOffsetSet = true;
    return m;
}

Message behaviourMessageOf(const std::string& code) { return typedText(3, code); }

std::string code(const Message& m) {
    // +0xc + 4: a message with no buffer reads at 4
    if (!m.hasBuffer) {
        if (strictMode()) strictCrash("CNetBehaviourMessage::getCode 0x10081920 (+0xc 0)");
        return "";
    }
    if (m.buffer.size() <= 4) {
        if (strictMode()) strictCrash("CNetBehaviourMessage::getCode 0x10081920 (past the buffer)");
        return "";
    }
    size_t e = m.buffer.find('\0', 4);
    if (e == std::string::npos) {
        if (strictMode()) strictCrash("CNetBehaviourMessage::getCode 0x10081920 (no NUL in the buffer)");
        return m.buffer.substr(4);
    }
    return m.buffer.substr(4, e - 4);
}

int32_t variableType(const Message& m) {
    if (!m.hasBuffer || !m.valueOffsetSet || (size_t)m.valueOffset + 4 > m.buffer.size()) {
        if (strictMode()) strictCrash("CNetVariableMessage::getVariableType 0x10081760 (past the buffer)");
        return 0;
    }
    return (int32_t)get32(m.buffer, (size_t)m.valueOffset);
}

bool variable(const Message& m, Value& out) {
    if (!m.hasBuffer || !m.valueOffsetSet) {
        if (strictMode()) strictCrash("CNetVariableMessage::getVariable 0x10081770 (+0xc / +0x10 unset)");
        return false;
    }
    // netrestore 0x100b3bc0 = riwc 0x100bbe90 (the pools' alloc inlined; the listing returns from each case)
    return netrestoreValue(m.buffer, (size_t)m.valueOffset, out);
}

// ---- CNetPlayerInfo -------------------------------------------------------------------------------------------

PlayerInfo::PlayerInfo(uint32_t id_, bool hasName, const std::string& ansi) : id(id_) {
    if (!hasName) {
        // operator=(char*) of the stack buffer WideCharToMultiByte never wrote
        if (strictMode()) strictCrash("CNetPlayerInfo(id, info) 0x100bfa60 (no pwszName: the stack buffer)");
        return;
    }
    // 0xff bytes at most, the byte 0x102 put to 0 after (a buffer the conversion filled stops at its NUL)
    name = ansi.substr(0, std::min<size_t>(ansi.size(), 0xfe));
}

// ---- CNetworkServer -------------------------------------------------------------------------------------------

NetworkServer*& NetworkServer::pInstance() {
    static NetworkServer* p = nullptr;
    return p;
}

int32_t ServerHandler::handle(uint32_t msgId, PlayerMsg* msg) {
    NetworkServer* s = NetworkServer::pInstance();
    if (msgId == kCreatePlayer) {
        if (s && msg) s->onCreatePlayer(*msg);
    } else if (msgId == kDestroyPlayer) {
        if (s && msg) s->onDestroyPlayer(*msg);
    }
    return 0;
}

NetworkServer::NetworkServer(void* w) : window(w) { pInstance() = this; }

NetworkServer::~NetworkServer() {
    stop();
    // +0x18 and +0x1c deleted (vt 0 (1)); pInstance is left
}

void NetworkServer::start() {
    if (started) return;
    DPlayOs& os = *dplayOs();
    os.coInitializeEx();
    server = os.coCreateInstance(Clsid::Server);
    serverReleased = false;
    if (!live(server, "CNetworkServer::start 0x100c0a24 (Initialize through a null server)")) return;
    os.serverInitialize(server, &handler);
    Com address = os.coCreateInstance(Clsid::Address);
    if (!live(address, "CNetworkServer::start 0x100c0a50 (SetSP through a null address)")) return;
    os.addressSetSpTcpip(address);
    os.addressAddPort(address, 0x1235);
    os.serverHost(server, address, "PIKLIBSESS");
    os.release(address);
    started = true;
}

void NetworkServer::stop() {
#ifdef BLOOMOO_HAS_riu
    if (riu) return stopRiu();
#endif
    started = false;
    for (PlayerInfo* p : players) delete p;
    if (server) {
        DPlayOs& os = *dplayOs();
        os.serverClose(server);
        os.release(server);
        server = 0;
    }
    players.clear();
}

PlayerInfo* NetworkServer::find(const std::string& name) {
    for (PlayerInfo* p : players)
        if (p && p->name == name) return p;
    return nullptr;
}

void NetworkServer::send(const std::string& name, const Message& m) {
    PlayerInfo* p = name.empty() ? nullptr : find(name);
    const uint32_t id = p ? p->id : 0;
    // {+8, +0xc}: a message whose length was never set sends what the heap had
    if (!m.lengthSet && strictMode()) strictCrash("CNetworkServer::send 0x100c0d50 (+8 never written)");
    if (!live(server, "CNetworkServer::send 0x100c0e1c (SendTo through a null +0x14)")) return;
    if (serverReleased) {
        if (strictMode()) strictCrash("CNetworkServer::send 0x100850e0 (SendTo through the released +0x10, riu)");
        return;
    }
    dplayOs()->serverSendTo(server, id, m.hasBuffer ? m.buffer : std::string());
}

PlayerInfo* NetworkServer::getLatestPlayer() { return players.empty() ? nullptr : players.back(); }

void NetworkServer::onCreatePlayer(PlayerMsg& msg) {
    DPlayOs& os = *dplayOs();
    if (!live(server, "CNetworkServer::onCreatePlayer 0x100c0bb8 (GetClientInfo through a null +0x14)")) return;
    uint32_t size = 0;
    std::string name;
    bool hasName = false;
    if (os.serverGetClientInfo(server, msg.id, false, size, name, hasName) != kBufferTooSmall) return;
    // a zeroed buffer of that size, dwSize 0x18, the second call fills it
    os.serverGetClientInfo(server, msg.id, true, size, name, hasName);
    auto* p = new PlayerInfo(msg.id, hasName, name);
    players.push_back(p);
    msg.context = p;
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onNewPlayer(p);
}

void NetworkServer::onDestroyPlayer(PlayerMsg& msg) {
    PlayerInfo* p = msg.context;
    if (!p) return;
    // a copy of +0x18 (vt 0x18), walked to the count +0x18 had before the loop
    const std::vector<PlayerInfo*> copy = players;
    const size_t n = players.size();
    for (size_t i = 0; i < n; i++) {
        PlayerInfo* q = copy[i];
        if (p != q) continue;
        players.erase(std::find(players.begin(), players.end(), q));
        for (size_t k = 0; k < notifiers.size(); k++) notifiers[k]->onDestroyPlayer(q);
        delete q;
    }
}

void NetworkServer::removeNotifier(ServerListener* l) {
    auto it = std::find(notifiers.begin(), notifiers.end(), l);
    if (it != notifiers.end()) notifiers.erase(it);
}

// ---- CNetworkClient -------------------------------------------------------------------------------------------

NetworkClient*& NetworkClient::pInstance() {
    static NetworkClient* p = nullptr;
    return p;
}

int32_t ClientHandler::handle(uint32_t msgId, ClientMsg* msg) {
    NetworkClient* c = NetworkClient::pInstance();
    if (!c) return 0;
    if (msgId == kEnumHostsResponse) {
        if (msg) c->onHostResponse(*msg);
    } else if (msgId == kReceive) {
        if (msg) c->onReceived(*msg);
    } else if (msgId == kTerminateSession) {
        c->onHostClosed();
    }
    return 0;
}

NetworkClient::NetworkClient(void* w) : window(w) { pInstance() = this; }

NetworkClient::~NetworkClient() {
    // riu 0x100843f0: disconnect 0x10084700, then +0x70 deleted
#ifdef BLOOMOO_HAS_riu
    if (riu) disconnectRiu();
    else
#endif
    closeAll();
}

void NetworkClient::closeAll() {
    DPlayOs& os = *dplayOs();
    if (client) {
        os.clientClose(client);
        os.release(client);
        client = 0;
    }
    if (aux) {
        os.auxClose(aux);
        os.release(aux);
        aux = 0;
    }
    connected = false;
}

void NetworkClient::connect() {
    if (connecting || connected) return;
    connecting = true;
    DPlayOs& os = *dplayOs();
    os.coInitializeEx();
    client = os.coCreateInstance(Clsid::Client);
    aux = os.coCreateInstance(Clsid::ClientAux);
    clientReleased = auxReleased = false;
    if (!live(client, "CNetworkClient::connect 0x100c0048 (Initialize through a null +0x1c)")) return;
    os.clientInitialize(client, &handler);
    if (!live(aux, "CNetworkClient::connect 0x100c005e (Initialize through a null +0x20)")) return;
    os.auxInitialize(aux);
    Com dev = os.coCreateInstance(Clsid::Address);
    if (!live(dev, "CNetworkClient::connect 0x100c0089 (SetSP through a null address)")) return;
    os.addressSetSpTcpip(dev);
    Com hostAddr = os.coCreateInstance(Clsid::Address);
    if (!live(hostAddr, "CNetworkClient::connect 0x100c00ac (SetSP through a null address)")) return;
    os.addressSetSpTcpip(hostAddr);
    os.addressAddPort(hostAddr, 0x1235);
    os.clientEnumHosts(client, hostAddr, dev);
    os.release(dev);
    os.release(hostAddr);
}

void NetworkClient::disconnect() {
#ifdef BLOOMOO_HAS_riu
    if (riu) return disconnectRiu();
#endif
    closeAll();
}

void NetworkClient::onHostResponse(ClientMsg& msg) {
#ifdef BLOOMOO_HAS_riu
    if (riu) return onHostResponseRiu(msg);
#endif
    DPlayOs& os = *dplayOs();
    if (!live(msg.sender, "CNetworkClient::onHostResponse 0x100c01ca (Duplicate through a null address)")) return;
    host = os.addressDuplicate(msg.sender);
    if (!live(msg.device, "CNetworkClient::onHostResponse 0x100c01d7 (Duplicate through a null address)")) return;
    device = os.addressDuplicate(msg.device);
    const std::string name = getPlayerName();
    if (!live(client, "CNetworkClient::onHostResponse 0x100c026e (SetClientInfo through a null +0x1c)")) return;
    os.clientSetClientInfo(client, name);
    os.clientConnect(client, host, device);
    if (!live(host, "CNetworkClient::onHostResponse 0x100c02a6 (GetURLA through a null +0x14)")) return;
    const std::string url = os.addressGetUrl(host);
    connecting = false;
    connected = true;
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onConnected(getHostName(url.c_str()));
}

void NetworkClient::onReceived(ClientMsg& msg) {
    if (msg.data.size() < 4 && strictMode()) strictCrash("CNetworkClient::onReceived 0x100c03b4 (the data's first dword)");
    const uint32_t t = get32(msg.data, 0);
    Message m;
    bool made = true;
    if (t == 1) m = cmdMessageRaw(msg.data);
    else if (t == 2) m = variableMessageRaw(msg.data);
    else if (t == 3) m = behaviourMessageRaw(msg.data);
    else made = false;
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onMessage(made ? &m : nullptr);
}

void NetworkClient::onHostClosed() {
    // riu 0x10084840: disconnect 0x10084700 itself (ric inlines it)
#ifdef BLOOMOO_HAS_riu
    if (riu) disconnectRiu();
    else
#endif
    closeAll();
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onConnectionClosed();
}

void NetworkClient::send(const Message& m) {
    if (!live(client, "CNetworkClient::send 0x100c056d (Send through a null +0x1c)")) return;
    if (clientReleased) {
        if (strictMode()) strictCrash("CNetworkClient::send 0x10084a30 (Send through the released +0x18, riu)");
        return;
    }
    dplayOs()->clientSend(client, m.hasBuffer ? m.buffer : std::string());
}

std::string NetworkClient::getPlayerName() {
#ifdef BLOOMOO_HAS_riu
    if (riu) return getPlayerNameRiu();
#endif
    std::string n = "SUPERUSER";
    if (window && config) n = config("PLAYER", "NAME");
    return n;
}

std::string NetworkClient::getHostName(const char* url) {
    const std::string s = url ? url : "";
    // indexOf("host", 0) 0x100d5a30: -1 when absent, so Right(8)
    size_t f = s.find("host");
    const int i = f == std::string::npos ? -1 : (int)f;
    // Right(n) 0x100d32a0: the text from +0xc + n to its NUL. the CXString(url) built inline mallocs its +8 and
    // strcpy's the url: past the NUL inside the block the heap's bytes, taken as 0 (script::xInBlock); from +8 on
    // the read leaves the block
    const size_t from = (size_t)(i + 9);
    if (!script::xInBlock(script::xOf(s), (int)from) && strictMode())
        strictCrash("CXString::Right 0x100d32a0 (outside the block, getHostName 0x100c065b)");
    std::string r = from <= s.size() ? s.substr(from) : "";
    size_t semi = r.find(';');
    if (semi != std::string::npos) r = r.substr(0, semi);
    return r;
}

void NetworkClient::removeNotifier(ClientListener* l) {
    auto it = std::find(notifiers.begin(), notifiers.end(), l);
    if (it != notifiers.end()) notifiers.erase(it);
}

// ---- CMC_NetServer / CMC_NetClient ----------------------------------------------------------------------------

void onNetChangeRic(Object& o, const Value& v) {
    if (o.signalFlag("ONNETCHANGE")) o.onSignal("ONNETCHANGE");
    if (auto* var = dynamic_cast<Variable*>(&o)) var->set(v);
}

void onMessageRic(Object& self, Message* m) {
    if (!m) {
        if (strictMode()) strictCrash("CMC_NetServer::onMessage 0x10082390 / CMC_NetClient::onMessage 0x10080a50 (+4 of null)");
        return;
    }
    Container* c = self.container();
    if (m->type == 1) {
        self.onSignal("ONCOMMAND^" + code(*m));
    } else if (m->type == 2) {
        Object* o = c ? c->getObject(code(*m)) : nullptr;
        if (!o) return;
        Value v;
        // an unknown type id is a call through null in netrestore
        if (!variable(*m, v)) return;
        if (!dynamic_cast<Variable*>(o)) {
            // vt 0xb4 of an object that is no variable is its own slot
            if (strictMode()) strictCrash("CMC_NetServer::onMessage 0x10082390 (vt 0xb4 of no variable)");
            return;
        }
        onNetChangeRic(*o, v);
        // CMC_Object::flush(the restored one, false): the pool's slot is free again (the port keeps no pool)
    } else if (m->type == 3) {
        Behaviour b(c, "temp", code(*m));
        b.init();
        b.run(&self, nullptr, false);
    }
}

std::unique_ptr<NetOwn> makeServerRic(Object& self, void* window) {
    return std::make_unique<ServerRic>(self, window);
}

std::unique_ptr<NetOwn> makeClientRic(Object& self, void* window) {
    return std::make_unique<ClientRic>(self, window);
}

ServerRic::ServerRic(Object& s, void* window) : self(s) {
    server = new NetworkServer(window);
    server->addNotifier(this);
}

ServerRic::~ServerRic() {
    delete server;
    server = nullptr;
}

void ServerRic::sendCmd(const std::string& target, const std::string& command) {
    Message m = cmdMessageOf(command);
    server->send(target, m);
}

void ServerRic::sendVar(Object& var) {
    Message m;
    if (!variableMessageOf(var, m)) return;
    server->send("", m);
}

void ServerRic::onNewPlayer(PlayerInfo*) { self.onSignal("ONNEWPLAYER"); }

void ServerRic::onDestroyPlayer(PlayerInfo* p) {
    destroyedName = p ? p->name : "";
    self.onSignal("ONDESTROYPLAYER");
}

void ServerRic::onMessage(Message* m) { onMessageRic(self, m); }

bool ServerRic::call(const std::string& m, script::Args& a, Value& out) {
    out = {};
    if (m == "START") {
        server->start();
        return true;
    }
    if (m == "STOP") {
        server->stop();
        return true;
    }
    if (m == "GETLATESTPLAYERNAME") {
        // getLatestPlayerName 0x10082ce0: an allocString, set to the latest player's name when there is one
        PlayerInfo* p = server->getLatestPlayer();
        out = Value::ofStr(p ? p->name : "");
        return true;
    }
    if (m == "ISSTARTED") {
        out = Value::ofBool(server->isStarted());
        return true;
    }
    if (m == "SENDCMD") {
        // sendCmd 0x10082d20: one argument is the command to everyone (""); else the first is the target ("" when
        // getParameter gave null) and the second the command, both through CMC_String::getValue
        std::string target, command;
        if (a.size() == 1) {
            command = stringParameter(a, 0, "CMC_NetServer_Runner::sendCmd 0x10082d4f (getParameter 0)");
        } else {
            target = stringParameter(a, 0, "CMC_NetServer_Runner::sendCmd 0x10082dc8 (getParameter 0)");
            command = stringParameter(a, 1, "CMC_NetServer_Runner::sendCmd 0x10082dd9 (getParameter 1)");
        }
        sendCmd(target, command);
        return true;
    }
    if (m == "GETDESTROYEDNAME") {
        out = Value::ofStr(getDestroyedName());  // 0x10082ec0
        return true;
    }
    return false;
}

ClientRic::ClientRic(Object& s, void* window) : self(s) {
    client = new NetworkClient(window);
    client->config = [](const std::string& sec, const std::string& key) { return iniGet(sec, key); };
    client->addNotifier(this);
}

ClientRic::~ClientRic() {
    delete client;
    client = nullptr;
}

void ClientRic::sendCmd(const std::string& command) {
    Message m = cmdMessageOf(command);
    client->send(m);
}

void ClientRic::sendVar(Object& var) {
    Message m;
    if (!variableMessageOf(var, m)) return;
    client->send(m);
}

void ClientRic::onConnected(const std::string&) { self.onSignal("ONCONNECTED"); }

void ClientRic::onConnectionClosed() { self.onSignal("ONCONNECTIONCLOSED"); }

void ClientRic::onMessage(Message* m) { onMessageRic(self, m); }

bool ClientRic::call(const std::string& m, script::Args& a, Value& out) {
    out = {};
    if (m == "CONNECT") {
        client->connect();
        return true;
    }
    if (m == "DISCONNECT") {
        client->disconnect();
        return true;
    }
    // the CMC_Bool is made and set (client +0x71 / +0x70), the result is esi 0
    if (m == "ISCONNECTING" || m == "ISCONNECTED") return true;
    if (m == "SENDCMD") {
        // sendCmd 0x100812b0: getParameter(0) through CMC_String::getValue
        sendCmd(stringParameter(a, 0, "CMC_NetClient_Runner::sendCmd 0x100812c4 (getParameter 0)"));
        return true;
    }
    return false;
}

}
