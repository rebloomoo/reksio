// riu's own network code (net_riu.h; the riu members of net_ric_riu.h): RiU-piklib71/PIKLIB71.dll, read with rea ghidra
// through the u7 job server (decompiles, and the listings of 0x10084740 / 0x10084450 / 0x1005dd00)
#include "objects/net_riu.h"

#include "objects/behaviour.h"
#include "objects/net_ric_riu.h"

namespace bloomoo::objects {

namespace netriu {

NetPeerRiu::NetPeerRiu(Container* c, std::string name) : Object(c, std::move(name), TNetPeer) {}

std::vector<std::string> NetPeerRiu::signalNames() const {
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCONNECTED", "ONCLOSED", "ONRECEIVED"};
}

Value NetPeerRiu::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "CONNECT" || m == "CLOSE" || m == "SEND" || m == "GETRECEIVED") return {};
    return Object::call(ctx, m, a);
}

}  // namespace netriu

namespace netric {

namespace {
bool alive(Com o, bool released, const char* nullWhere, const char* releasedWhere) {
    if (!o) {
        if (strictMode()) strictCrash(nullWhere);
        return false;
    }
    if (released) {
        if (strictMode()) strictCrash(releasedWhere);
        return false;
    }
    return true;
}
}  // namespace

void NetworkServer::stopRiu() {
    started = false;
    for (PlayerInfo* p : players) delete p;
    if (server) {
        if (serverReleased) {
            // 0x10084e70: Close (vt 0x5c) through the server a stop before released
            if (strictMode()) strictCrash("CNetworkServer::stop 0x10084e20 (Close through the released +0x10)");
        } else {
            DPlayOs& os = *dplayOs();
            os.serverClose(server);
            os.release(server);
            serverReleased = true;
        }
    }
    players.clear();
}

void NetworkClient::disconnectRiu() {
    DPlayOs& os = *dplayOs();
    if (client) {
        if (clientReleased) {
            if (strictMode()) strictCrash("CNetworkClient::disconnect 0x10084700 (Close through the released +0x18)");
        } else {
            os.clientClose(client);
            os.release(client);
            clientReleased = true;
        }
    }
    if (aux) {
        if (auxReleased) {
            if (strictMode()) strictCrash("CNetworkClient::disconnect 0x10084700 (+0x24 through the released +0x1c)");
        } else {
            os.auxClose(aux);
            os.release(aux);
            auxReleased = true;
        }
    }
    connected = false;
}

std::string NetworkClient::getPlayerNameRiu() {
    if (!window) {
        if (strictMode()) strictCrash("CNetworkClient::getPlayerName 0x1008446e (+0x30 of a null window)");
        return "";
    }
    return config ? config("PLAYER", "NAME") : "";
}

void NetworkClient::onHostResponseRiu(ClientMsg& msg) {
    DPlayOs& os = *dplayOs();
    if (!alive(msg.sender, false, "CNetworkClient::onHostResponse 0x10084740 (Duplicate through a null address)", ""))
        return;
    host = os.addressDuplicate(msg.sender);
    if (!alive(msg.device, false, "CNetworkClient::onHostResponse 0x10084740 (Duplicate through a null address)", ""))
        return;
    device = os.addressDuplicate(msg.device);
    // the name through 0x100842c0 (MultiByteToWideChar into 0x104 wide chars, the last one 0)
    const std::string name = getPlayerName();
    if (!alive(client, clientReleased, "CNetworkClient::onHostResponse 0x100847db (SetClientInfo through a null +0x18)",
               "CNetworkClient::onHostResponse 0x100847db (SetClientInfo through the released +0x18)"))
        return;
    os.clientSetClientInfo(client, name);
    os.clientConnect(client, host, device);
    connecting = false;
    connected = true;
    for (size_t i = 0; i < notifiers.size(); i++) notifiers[i]->onConnected("");
}

std::unique_ptr<NetOwn> makeServerRiu(Object& self, void* window) {
    auto s = std::make_unique<ServerRic>(self, window);
    s->server->riu = true;
    return s;
}

std::unique_ptr<NetOwn> makeClientRiu(Object& self, void* window) {
    auto c = std::make_unique<ClientRic>(self, window);
    c->client->riu = true;
    return c;
}

}  // namespace netric

}  // namespace bloomoo::objects
