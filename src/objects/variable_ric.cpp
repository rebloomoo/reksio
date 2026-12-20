// ric's CMC_Variable code that differs from the other games' (RiC-Patched/PIKLIB8.dll, read with rea ghidra). the
// rest is variable.cpp's, the runner handlers riwc's (variable_riwc_ric.cpp)
#include "engine/game_coll_ric.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/net.h"
#include "objects/variable.h"

namespace bloomoo::engine {

// CMC_Variable::onChange 0x100ae510, past the signals and the TOINI PutString: when +0x4d is 1 (NETNOTIFY alone in ric,
// the ctor 0x100adda0), getObject(+0x3c, "NETSERVER") and getObject("NETCLIENT"), neither tested for null (riwc / N
// test both): the server's +0x50 (its CNetworkServer) +0x20 is 1 (started) gives CMC_NetServer::sendVar(this), else
// the client's +0x50 +0x70 (connected) CMC_NetClient::sendVar. a name missing is a read through null, an object of
// another type under it reads that object's own +0x50: strict stops, the guard sends nothing. no ric script sets
// NETNOTIFY, and none makes a NETSERVER or NETCLIENT
void variableNetNotifyRic(objects::Variable& v) {
    objects::Container* c = v.container();
    objects::Object* so = c ? c->getObject("NETSERVER") : nullptr;
    objects::Object* co = c ? c->getObject("NETCLIENT") : nullptr;
    auto* srv = dynamic_cast<objects::NetServer*>(so);
    if (!srv) {
        if (objects::strictMode())
            objects::strictCrash(so ? "CMC_Variable::onChange 0x100ae510 (NETSERVER is no CMC_NetServer)"
                                    : "CMC_Variable::onChange 0x100ae510 (no NETSERVER: a read through null)");
        return;
    }
    if (srv->isStarted()) {
        srv->sendVar("", &v);
        return;
    }
    auto* cli = dynamic_cast<objects::NetClient*>(co);
    if (!cli) {
        if (objects::strictMode())
            objects::strictCrash(co ? "CMC_Variable::onChange 0x100ae510 (NETCLIENT is no CMC_NetClient)"
                                    : "CMC_Variable::onChange 0x100ae510 (no NETCLIENT: a read through null)");
        return;
    }
    if (cli->isConnected()) cli->sendVar("", &v);
}

}
