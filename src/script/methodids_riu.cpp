// the method names the port's runner tables have and riu's do not, for the scene group's runners: CMC_Runner's
// (every type's), BEHAVIOUR, CONDITION / COMPLEXCONDITION, SCENE, APPLICATION, EPISODE and CNVLOADER. every
// prepareMthHashSet of RiU-piklib71/PIKLIB71.dll (the census read with rea ghidra)
// against methodids.cpp, methodids_rikwa.cpp and methodids_riwc.cpp. CMC_Runner::prepareMthHashSet 0x10061130 gives
// 0x1000..0x1007 (SEND, ADDTOGROUP, ADDTOARRAY, GETNAME, CLONE, ADDBEHAVIOUR, GETCLONEINDEX, MSGBOX) and run 0x10061b40
// swaps ADDTOGROUP / ADDTOARRAY as the other dlls do. the other runners' lacks are their owners' (riu-animo, -coll,
// -text, -btn, -seq)
#include "engine/game_scene_riu.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

namespace {
struct Lack {
    const char* runner;  // the runner's table, as methodids.cpp names it; "" is CMC_Runner's, every type's
    const char* name;
};
const Lack kLacks[] = {
    {"", "GETCLONESNO"},
    {"", "OVERIDESIGNALS"},
    {"", "REMOVEALLBEHAVIOURS"},
    {"", "REMOVEBEHAVIOUR"},
    {"", "REMOVEBEHAVIOURFORCE"},
    {"", "RESETCLONES"},
    {"Behaviour", "BREAK"},
    {"Behaviour", "DISABLE"},
    {"Behaviour", "ENABLE"},
    {"BasicCondition", "ONE_BREAK"},
    {"Scene", "GETELEMENTSNO"},
    {"Scene", "GETMAXHSPRIORITY"},
    {"Scene", "GETMINHSPRIORITY"},
    {"Scene", "GETOBJECTS"},
    {"Scene", "GETPLAYINGANIMO"},
    {"Scene", "GETRUNNINGTIMER"},
    {"Scene", "ISPAUSED"},
    {"Scene", "PAUSE"},
    {"Scene", "RESUME"},
    {"Scene", "RESUMEONLY"},
    {"Scene", "RESUMESEQONLY"},
    {"Scene", "SETMAXHSPRIORITY"},
    {"Scene", "SETMINHSPRIORITY"},
    {"Scene", "TOTIME"},
    {"Application", "EXISTSENV"},
    {"Application", "GETPLAYER"},
    {"Application", "RELOAD"},
    {"Application", "RUNENV"},
    {"Application", "STARTDRAGGINGWINDOW"},
    {"Application", "STOPDRAGGINGWINDOW"},
    {"Application", "STOREBINARY"},
    {"Episode", "GETCURRENTSCENE"},
};
}

bool runnerLacksRiuScene(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    for (const Lack& l : kLacks) {
        if (m != l.name) continue;
        if (!*l.runner) return true;
        if (runner && std::strcmp(runner, l.runner) == 0) return true;
    }
    return false;
}

}
