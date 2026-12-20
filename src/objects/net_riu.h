#pragma once
// riu's own network code (RiU-piklib71/PIKLIB71.dll, read with rea ghidra through the u7 job server): the riu paths of
// CNetworkClient / CNetworkServer (net_ric_riu.h, the members marked riu) and CMC_NetPeer, which ric has not
#include "objects/object.h"

#include <string>
#include <vector>

namespace bloomoo::objects::netriu {

// CMC_NetPeer of riu: a plain CMC_Object of type 0x7da (CMC_NetPeer(CWindow*, CMC_Scene*, CMElement*) 0x1005d8e0:
// CMC_Object(scene, element, 0x7da), its vtable, initializeBehaviours), with no socket and no queue. unreachable in
// riu: the ctor's only reference is the export table (0x100c4b8c), the runner's run (0x1005dd00) only its vtable
// (0x100b65d8), and no riu script has a NETPEER
class NetPeerRiu : public Object {
public:
    NetPeerRiu(Container* c, std::string name);
    // getBehavioursList 0x1005d950: ONINIT, ONDONE, ONSIGNAL, ONCONNECTED, ONCLOSED, ONRECEIVED
    std::vector<std::string> signalNames() const override;
    // CMC_NetPeer_Runner::run 0x1005dd00 (ids from prepareMthHashSet 0x1005dd40: 1 CONNECT, 2 CLOSE, 3 SEND,
    // 4 GETRECEIVED): the jump table 0x1005dd30 sends all four to 0x1005dd2b, null and nothing done; the rest to
    // CMC_Runner::run 0x10061b40
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;
};

}
