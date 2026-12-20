// CMC_NetServer and CMC_NetClient in a save state (engine/state/registry.h). a session is the machines' and the
// wire's, not the game's alone: a state holds the objects closed. the fields a script reads with no session are
// stored; a server that is started, a client that is connected or a message not yet handed to the scripts refuses
// the save by name, and a load leaves both closed, as a start does
#include "objects/net.h"
#include "objects/object_state.h"

namespace bloomoo::engine::state {

using objects::NetClient;
using objects::NetPeer;
using objects::NetServer;

template <>
struct StateIo<NetPeer> {
    // the peer's part: the latest text (+0x54), the queue's switch, the text the game's own classes keep
    static void save(SaveCtx& c, Writer& w, const NetPeer& o, objects::NetOwn* own, bool open) {
        w.str(o.latestText);
        w.flag(o.queueOff);
        std::string* kept = own ? own->kept() : nullptr;
        w.str(kept ? *kept : std::string());
        if (open || (own && own->open())) c.notSerialized("a network session under way (" + c.pathOf(&o) + ")");
        if (!o.queue_.empty()) c.notSerialized("a network message not handed on yet (" + c.pathOf(&o) + ")");
    }
    static void load(LoadCtx&, Reader& r, NetPeer& o, objects::NetOwn* own) {
        o.latestText = r.str();
        o.queueOff = r.flag();
        std::string kept = r.str();
        if (own && own->kept()) *own->kept() = kept;
    }
};

template <>
struct StateIo<NetServer> {
    // version 1: the peer's part, the logged player's name (+0x6c), the port
    static void save(SaveCtx& c, Writer& w, const NetServer& o) {
        StateIo<NetPeer>::save(c, w, o, o.ric.get(), o.started);
        w.str(o.loggedPlayerName);
        w.i32(o.port);
    }
    static void load(LoadCtx& c, Reader& r, NetServer& o) {
        StateIo<NetPeer>::load(c, r, o, o.ric.get());
        o.loggedPlayerName = r.str();
        o.port = r.i32();
    }
};

template <>
struct StateIo<NetClient> {
    // version 1: the peer's part, the host (+0x24), the port
    static void save(SaveCtx& c, Writer& w, const NetClient& o) {
        StateIo<NetPeer>::save(c, w, o, o.ric.get(), o.connected);
        w.str(o.host);
        w.i32(o.port);
    }
    static void load(LoadCtx& c, Reader& r, NetClient& o) {
        StateIo<NetPeer>::load(c, r, o, o.ric.get());
        o.host = r.str();
        o.port = r.i32();
    }
};

void registerNetState(Registry& reg) {
    reg.type<NetServer>("NETSERVER", 1, kObjs);
    reg.type<NetClient>("NETCLIENT", 1, kObjs);
}

}
