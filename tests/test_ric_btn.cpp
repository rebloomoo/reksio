// the net group of ric's port (RiC-Patched/PIKLIB8.dll): ric's
// CNetworkServer / CNetworkClient over DirectPlay 8 (refused, and with a test DPlayOs that answers), the messages,
// CMC_NetServer / CMC_NetClient's runners, and the other games' net objects unchanged
#include <doctest.h>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/game_btn_ric.h"
#include "objects/container.h"
#include "objects/net.h"
#include "objects/net_ric_riu.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <cstdio>
#include <functional>
#include <sys/wait.h>
#include <unistd.h>

using namespace bloomoo;
using objects::Container;
using objects::Object;
using script::Value;
namespace nr = objects::netric;

namespace {
const engine::GameProfile& ricRow() {
    static const engine::GameProfile g = [] {
        engine::GameProfile p = engine::gameRiwc;
        p.key = "ric";
        engine::applyRicBtn(p);
        return p;
    }();
    return g;
}

struct RicScope {
    const engine::GameProfile* was;
    RicScope() : was(engine::swapGame(&ricRow())) {}
    ~RicScope() { engine::swapGame(was); }
};

// runs fn in a child with strict mode on; true when it aborted (strictCrash)
bool strictStops(const std::function<void()>& fn) {
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stderr);
        std::freopen("/dev/null", "w", stdout);
        objects::strictMode() = true;
        fn();
        _exit(0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return !(WIFEXITED(st) && WEXITSTATUS(st) == 0);
}

// a DirectPlay that answers: every object made is a number, every call is written down
struct FakeOs : nr::DPlayOs {
    std::vector<std::string> log;
    nr::Com next = 100;
    std::string clientName = "BOB";
    bool hasName = true;
    std::string url = "x-directplay:/provider=%7BEBFE7BA0%7D;hostname=10.1.2.3;port=4661";
    std::vector<std::pair<uint32_t, std::string>> sent;
    nr::ServerHandler* serverHandler = nullptr;
    nr::ClientHandler* clientHandler = nullptr;
    int32_t coInitializeEx() override {
        log.push_back("CoInitializeEx");
        return 0;
    }
    nr::Com coCreateInstance(nr::Clsid c) override {
        log.push_back("CoCreateInstance " + std::to_string((int)c));
        return next++;
    }
    void release(nr::Com o) override { log.push_back("Release " + std::to_string(o)); }
    int32_t serverInitialize(nr::Com, nr::ServerHandler* h) override {
        serverHandler = h;
        log.push_back("Server::Initialize");
        return 0;
    }
    int32_t serverHost(nr::Com, nr::Com a, const std::string& s) override {
        log.push_back("Server::Host " + std::to_string(a) + " " + s);
        return 0;
    }
    int32_t serverGetClientInfo(nr::Com, uint32_t id, bool withBuffer, uint32_t& size, std::string& name,
                                bool& has) override {
        log.push_back(std::string("Server::GetClientInfo ") + (withBuffer ? "buffer" : "size"));
        if (!withBuffer) {
            size = 0x40;
            return nr::kBufferTooSmall;
        }
        name = clientName;
        has = hasName;
        return 0;
    }
    int32_t serverSendTo(nr::Com, uint32_t id, const std::string& data) override {
        sent.push_back({id, data});
        return 0;
    }
    int32_t serverClose(nr::Com) override {
        log.push_back("Server::Close");
        return 0;
    }
    int32_t clientInitialize(nr::Com, nr::ClientHandler* h) override {
        clientHandler = h;
        log.push_back("Client::Initialize");
        return 0;
    }
    int32_t clientEnumHosts(nr::Com, nr::Com host, nr::Com dev) override {
        log.push_back("Client::EnumHosts " + std::to_string(host) + " " + std::to_string(dev));
        return 0;
    }
    int32_t clientConnect(nr::Com, nr::Com, nr::Com) override {
        log.push_back("Client::Connect");
        return 0;
    }
    int32_t clientSend(nr::Com, const std::string& data) override {
        sent.push_back({0, data});
        return 0;
    }
    int32_t clientSetClientInfo(nr::Com, const std::string& n) override {
        log.push_back("Client::SetClientInfo " + n);
        return 0;
    }
    int32_t clientClose(nr::Com) override {
        log.push_back("Client::Close");
        return 0;
    }
    int32_t auxInitialize(nr::Com) override {
        log.push_back("Aux::Initialize");
        return 0;
    }
    int32_t auxClose(nr::Com) override {
        log.push_back("Aux::Close");
        return 0;
    }
    int32_t addressSetSpTcpip(nr::Com a) override {
        log.push_back("Address::SetSP " + std::to_string(a));
        return 0;
    }
    int32_t addressAddPort(nr::Com a, uint32_t port) override {
        log.push_back("Address::AddComponent " + std::to_string(a) + " " + std::to_string(port));
        return 0;
    }
    nr::Com addressDuplicate(nr::Com a) override { return a + 1000; }
    std::string addressGetUrl(nr::Com) override { return url; }
};

struct FakeScope {
    FakeOs os;
    nr::DPlayOs* was;
    FakeScope() : was(nr::dplayOs()) { nr::dplayOs() = &os; }
    ~FakeScope() { nr::dplayOs() = was; }
};

struct Env {
    engine::ManualClock clk;
    engine::Engine eng{&clk};
    Container scene{nullptr, "S", objects::TScene};
    script::Ctx ctx;
    explicit Env(const std::vector<std::string>& lines) {
        scene.setEngine(&eng);
        ctx.cont = &scene;
        auto f = std::make_shared<script::CnvFile>(script::parseCnvLines(lines));
        eng.initObjects(eng.createObjects(&scene, f));
    }
};

struct Heard : nr::ServerListener, nr::ClientListener {
    std::vector<std::string> what;
    void onNewPlayer(nr::PlayerInfo* p) override { what.push_back("new " + p->name); }
    void onDestroyPlayer(nr::PlayerInfo* p) override { what.push_back("destroy " + p->name); }
    void onMessage(nr::Message* m) override { what.push_back(m ? "message " + std::to_string(m->type) + " " + nr::code(*m) : "message null"); }
    void onConnected(const std::string& h) override { what.push_back("connected " + h); }
    void onConnectionClosed() override { what.push_back("closed"); }
};
}

TEST_CASE("ric CMC_NetServer(window, app) 0x100819f0: its CNetworkServer, three signals, no poller; others unchanged") {
    Env e({});
    {
        RicScope r;
        objects::NetServer s(&e.scene);
        REQUIRE(s.ric);
        CHECK(s.name() == "NETSERVER");
        CHECK(s.signalNames() == std::vector<std::string>{"ONNEWPLAYER", "ONDESTROYPLAYER", "ONCOMMAND"});
        auto* own = dynamic_cast<nr::ServerRic*>(s.ric.get());
        REQUIRE(own);
        CHECK(nr::NetworkServer::pInstance() == own->server);
        CHECK(own->server->notifiers.size() == 1);
        CHECK_FALSE(own->server->isStarted());
        // the runner: ISSTARTED false, GETDESTROYEDNAME "", GETLATESTPLAYERNAME "" (no player)
        script::Args none;
        CHECK(s.call(e.ctx, "ISSTARTED", none).toBool() == false);
        CHECK(s.call(e.ctx, "GETDESTROYEDNAME", none).toStr() == "");
        CHECK(s.call(e.ctx, "GETLATESTPLAYERNAME", none).toStr() == "");
    }
    // rikn: the CMC_NetPeer one, four signals with ONTEXT
    objects::NetServer s(&e.scene);
    CHECK_FALSE(s.ric);
    CHECK(s.signalNames().size() == 4);
}

TEST_CASE("ric CNetworkServer::start 0x100c09a0 refused: strict stops at the null server, the guard leaves it unstarted") {
    RicScope r;
    Env e({});
    objects::NetServer s(&e.scene);
    script::Args none;
    CHECK(strictStops([&] { s.call(e.ctx, "START", none); }));
    CHECK(s.call(e.ctx, "START", none).isNull());
    CHECK(s.call(e.ctx, "ISSTARTED", none).toBool() == false);
    // send through the null +0x14: the dll crashes
    auto* own = dynamic_cast<nr::ServerRic*>(s.ric.get());
    CHECK(strictStops([&] { own->sendCmd("", "GO"); }));
    // the dtor (stop with no server) calls nothing
    CHECK_FALSE(strictStops([&] { s.ric.reset(); }));
}

TEST_CASE("ric CNetworkServer start, players, send, stop with a DirectPlay that answers") {
    RicScope r;
    FakeScope f;
    nr::NetworkServer srv(nullptr);
    Heard h;
    srv.addNotifier(&h);
    srv.start();
    CHECK(srv.isStarted());
    CHECK(f.os.log == std::vector<std::string>{"CoInitializeEx", "CoCreateInstance 0", "Server::Initialize",
                                               "CoCreateInstance 3", "Address::SetSP 101", "Address::AddComponent 101 4661",
                                               "Server::Host 101 PIKLIBSESS", "Release 101"});
    // a second start does nothing
    f.os.log.clear();
    srv.start();
    CHECK(f.os.log.empty());
    // CREATE_PLAYER through the handler: two GetClientInfo, the player kept and in the context, onNewPlayer
    nr::PlayerMsg pm;
    pm.id = 7;
    f.os.serverHandler->handle(nr::kCreatePlayer, &pm);
    REQUIRE(pm.context);
    CHECK(pm.context->name == "BOB");
    CHECK(srv.getLatestPlayer() == pm.context);
    CHECK(srv.find("BOB") == pm.context);
    CHECK(srv.find("ANN") == nullptr);
    CHECK(h.what == std::vector<std::string>{"new BOB"});
    // send: "" to everyone (0), a name to its DPNID, an unknown name to 0 too
    srv.send("", nr::cmdMessageOf("GO"));
    srv.send("BOB", nr::cmdMessageOf("GO"));
    srv.send("ANN", nr::cmdMessageOf("GO"));
    REQUIRE(f.os.sent.size() == 3);
    CHECK(f.os.sent[0].first == 0);
    CHECK(f.os.sent[1].first == 7);
    CHECK(f.os.sent[2].first == 0);
    CHECK(f.os.sent[0].second == std::string("\x01\0\0\0GO\0", 7));
    // a message id the handler has no case for: nothing
    f.os.serverHandler->handle(nr::kReceive, &pm);
    CHECK(h.what.size() == 1);
    // DESTROY_PLAYER: removed, told, deleted
    f.os.serverHandler->handle(nr::kDestroyPlayer, &pm);
    CHECK(h.what.back() == "destroy BOB");
    CHECK(srv.getLatestPlayer() == nullptr);
    // stop: Close, Release, not started
    f.os.log.clear();
    srv.stop();
    CHECK(f.os.log == std::vector<std::string>{"Server::Close", "Release 100"});
    CHECK_FALSE(srv.isStarted());
}

TEST_CASE("ric CNetPlayerInfo(id, info) 0x100bfa60: no pwszName reads the stack buffer") {
    nr::PlayerInfo p(3, true, "ANN");
    CHECK(p.getPlayerID() == 3);
    CHECK(p.name == "ANN");
    CHECK(strictStops([] { nr::PlayerInfo q(3, false, ""); }));
    nr::PlayerInfo q(3, false, "");
    CHECK(q.name.empty());
}

TEST_CASE("ric CMC_NetServer::onDestroyPlayer 0x10082290 / runner sendCmd 0x10082d20") {
    RicScope r;
    FakeScope f;
    Env e({});
    objects::NetServer s(&e.scene);
    auto* own = dynamic_cast<nr::ServerRic*>(s.ric.get());
    script::Args none;
    s.call(e.ctx, "START", none);
    CHECK(s.call(e.ctx, "ISSTARTED", none).toBool());
    nr::PlayerMsg pm;
    pm.id = 9;
    f.os.serverHandler->handle(nr::kCreatePlayer, &pm);
    CHECK(s.call(e.ctx, "GETLATESTPLAYERNAME", none).toStr() == "BOB");
    f.os.serverHandler->handle(nr::kDestroyPlayer, &pm);
    CHECK(own->getDestroyedName() == "BOB");
    CHECK(s.call(e.ctx, "GETDESTROYEDNAME", none).toStr() == "BOB");
    // SENDCMD: one argument the command to everyone; two the target then the command
    script::Args one = {Value::ofStr("JUMP")};
    CHECK(s.call(e.ctx, "SENDCMD", one).isNull());
    script::Args two = {Value::ofStr("NOBODY"), Value::ofStr("RUN")};
    s.call(e.ctx, "SENDCMD", two);
    REQUIRE(f.os.sent.size() == 2);
    CHECK(f.os.sent[0].second == std::string("\x01\0\0\0JUMP\0", 9));
    CHECK(f.os.sent[1].second == std::string("\x01\0\0\0RUN\0", 8));
    // no argument: getParameter past the vector
    CHECK(strictStops([&] { s.call(e.ctx, "SENDCMD", none); }));
    // an integer parameter read as a CMC_String
    script::Args num = {Value::ofInt(5)};
    CHECK(strictStops([&] { s.call(e.ctx, "SENDCMD", num); }));
}

TEST_CASE("ric CNetworkClient: connect 0x100bffa0, the handler 0x100bfb70, onHostResponse 0x100c0190, onReceived 0x100c0390") {
    RicScope r;
    FakeScope f;
    nr::NetworkClient c(nullptr);
    Heard h;
    c.addNotifier(&h);
    c.connect();
    CHECK(c.isConnecting());
    CHECK_FALSE(c.isConnected());
    CHECK(f.os.log == std::vector<std::string>{"CoInitializeEx", "CoCreateInstance 1", "CoCreateInstance 2",
                                               "Client::Initialize", "Aux::Initialize", "CoCreateInstance 3",
                                               "Address::SetSP 102", "CoCreateInstance 3", "Address::SetSP 103",
                                               "Address::AddComponent 103 4661", "Client::EnumHosts 103 102",
                                               "Release 102", "Release 103"});
    // a second connect while connecting does nothing
    f.os.log.clear();
    c.connect();
    CHECK(f.os.log.empty());
    // the host answers: no window, so "SUPERUSER"
    nr::ClientMsg m;
    m.sender = 50;
    m.device = 51;
    f.os.clientHandler->handle(nr::kEnumHostsResponse, &m);
    CHECK(f.os.log == std::vector<std::string>{"Client::SetClientInfo SUPERUSER", "Client::Connect"});
    CHECK(c.host == 1050);
    CHECK(c.device == 1051);
    CHECK_FALSE(c.isConnecting());
    CHECK(c.isConnected());
    CHECK(h.what == std::vector<std::string>{"connected 10.1.2.3"});
    // RECEIVE: a command, a behaviour, then an unknown type (onMessage(null))
    m.data = std::string("\x01\0\0\0HELLO\0", 10);
    f.os.clientHandler->handle(nr::kReceive, &m);
    m.data = std::string("\x03\0\0\0{X^SET(1);}\0", 16);
    f.os.clientHandler->handle(nr::kReceive, &m);
    m.data = std::string("\x09\0\0\0", 4);
    f.os.clientHandler->handle(nr::kReceive, &m);
    CHECK(h.what == std::vector<std::string>{"connected 10.1.2.3", "message 1 HELLO", "message 3 {X^SET(1);}",
                                             "message null"});
    // send through +0x1c
    c.send(nr::cmdMessageOf("UP"));
    CHECK(f.os.sent.back().second == std::string("\x01\0\0\0UP\0", 7));
    // TERMINATE_SESSION: both closed and released, not connected, onConnectionClosed
    f.os.log.clear();
    f.os.clientHandler->handle(nr::kTerminateSession, nullptr);
    CHECK(f.os.log == std::vector<std::string>{"Client::Close", "Release 100", "Aux::Close", "Release 101"});
    CHECK_FALSE(c.isConnected());
    CHECK(h.what.back() == "closed");
    // send with no client: through null
    CHECK(strictStops([&] { c.send(nr::cmdMessageOf("UP")); }));
}

TEST_CASE("ric CNetworkClient::getHostName 0x100c0590 and getPlayerName 0x100bfd60") {
    CHECK(nr::NetworkClient::getHostName("a;hostname=1.2.3.4;port=5") == "1.2.3.4");
    CHECK(nr::NetworkClient::getHostName("hostname=srv") == "srv");
    // no "host": indexOf -1, Right(8)
    CHECK(nr::NetworkClient::getHostName("0123456789;x") == "89");
    CHECK(nr::NetworkClient::getHostName(nullptr) == "");
    nr::NetworkClient c(nullptr);
    CHECK(c.getPlayerName() == "SUPERUSER");
    int w = 0;
    c.window = &w;
    c.config = [](const std::string& s, const std::string& k) { return s == "PLAYER" && k == "NAME" ? std::string() : "x"; };
    // the config's answer as it is, also an empty one
    CHECK(c.getPlayerName() == "");
}

TEST_CASE("ric CMC_NetClient_Runner::run 0x10080c70: ISCONNECTING / ISCONNECTED give null; refused connect") {
    Env e({});
    {
        RicScope r;
        objects::NetClient c(&e.scene);
        REQUIRE(c.ric);
        CHECK(c.signalNames() == std::vector<std::string>{"ONCONNECTED", "ONCOMMAND", "ONCONNECTIONCLOSED"});
        script::Args none;
        CHECK(c.call(e.ctx, "ISCONNECTED", none).isNull());
        CHECK(c.call(e.ctx, "ISCONNECTING", none).isNull());
        CHECK(strictStops([&] { c.call(e.ctx, "CONNECT", none); }));
        c.call(e.ctx, "CONNECT", none);
        auto* own = dynamic_cast<nr::ClientRic*>(c.ric.get());
        CHECK(own->client->isConnecting());
        // DISCONNECT keeps +0x71
        c.call(e.ctx, "DISCONNECT", none);
        CHECK(own->client->isConnecting());
    }
    // rikn's ISCONNECTED is a bool
    objects::NetClient c(&e.scene);
    CHECK_FALSE(c.ric);
    script::Args none;
    CHECK(c.call(e.ctx, "ISCONNECTED", none).type == script::VType::Bool);
}

TEST_CASE("ric messages: ctors 0x100812e0..0x10081860, getCode 0x10081920, the variable message") {
    nr::Message m = nr::netMessage(5);
    CHECK(m.type == 5);
    CHECK_FALSE(m.lengthSet);
    CHECK_FALSE(m.hasBuffer);
    CHECK(strictStops([&] { nr::code(m); }));
    nr::Message c = nr::cmdMessageOf("ABC");
    CHECK(c.type == 1);
    CHECK(c.length == 8);
    CHECK(nr::code(c) == "ABC");
    CHECK(nr::variableMessage().type == 1);
    CHECK(nr::behaviourMessage().type == 1);
    CHECK(nr::behaviourMessageOf("{}").type == 3);
    Env e({"OBJECT=V", "V:TYPE=INTEGER"});
    Object* v = e.scene.getObject("V");
    REQUIRE(v);
    dynamic_cast<objects::Variable*>(v)->set(Value::ofInt(42));
    nr::Message vm;
    REQUIRE(nr::variableMessageOf(*v, vm));
    CHECK(vm.type == 2);
    CHECK(vm.valueOffset == 6);
    CHECK(nr::code(vm) == "V");
    CHECK(nr::variableType(vm) == 1);
    Value out;
    REQUIRE(nr::variable(vm, out));
    CHECK(out.toInt() == 42);
}

TEST_CASE("ric CMC_NetClient::onMessage 0x10080a50: a received variable restores from +0 (its +0x10 is 0)") {
    RicScope r;
    Env e({"OBJECT=V", "V:TYPE=STRING"});
    Object* v = e.scene.getObject("V");
    REQUIRE(v);
    dynamic_cast<objects::Variable*>(v)->set(Value::ofStr("old"));
    // what onReceived makes of a sent variable message: +0x10 left 0, so netrestore reads the message's own type
    // dword (2, a STRING) and the name after it
    Object owner(&e.scene, "NETCLIENT", objects::TNetClient);
    nr::Message vm;
    REQUIRE(nr::variableMessageOf(*v, vm));
    nr::Message got = nr::variableMessageRaw(vm.buffer);
    nr::onMessageRic(owner, &got);
    CHECK(dynamic_cast<objects::Variable*>(v)->value().toStr() == "V");
    // a null message
    CHECK(strictStops([&] { nr::onMessageRic(owner, nullptr); }));
}
