// the method names rikn's, rikwa's or riwc's runner tables have and ric's do not: every prepareMthHashSet of
// RiC-Patched/PIKLIB8.dll (the census read with rea ghidra) against the port's tables
// (methodids.cpp, methodids_rikwa.cpp). the ids of a name ric has are the port's, but for CanvasObserver REDRAW
// (16, the port's 10), NetClient ISCONNECTED and NetServer ISSTARTED (4, the port's 3). ric's own names (NetClient
// ISCONNECTING, SENDCMD; NetServer GETLATESTPLAYERNAME, SENDCMD, GETDESTROYEDNAME) are not here
#include "engine/game_scene_ric.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

namespace {
struct Lack {
    const char* runner;  // the runner's table, as methodids.cpp names it; "" is CMC_Runner's, every type's
    const char* name;
};
// CMC_Runner::prepareMthHashSet 0x100905f0 and run 0x10091250: 0x60..0x6a, no 0x6b, 0x6c, 0x6d. the ANIMO names are
// animoLacksRic's (game_gfx_ric.cpp), the ARRAY, GROUPPED, SYSTEM and VARIABLE ones runnerLacksRicColl's
// (game_coll_ric.cpp); game_ric.cpp asks all three. NetServer and NetClient have none of the port's NetPeer names
// (CMC_NetServer_Runner::prepareMthHashSet 0x10082690, CMC_NetClient_Runner's 0x10080d30; ric-btn)
const Lack kLacks[] = {
    {"Application", "EXISTSENV"},
    {"Application", "GETPLAYER"},
    {"Application", "RELOAD"},
    {"Application", "STARTDRAGGINGWINDOW"},
    {"Application", "STOPDRAGGINGWINDOW"},
    {"Button", "SYN"},
    {"CanvasObserver", "GETBPP"},
    {"CanvasObserver", "GETGRAPHICSAT2"},
    {"CanvasObserver", "PASTE"},
    {"Canvas", "GETHEIGHT"},
    {"Canvas", "GETNUMVISIBLEPIXELS"},
    {"Canvas", "GETPOSITIONX"},
    {"Canvas", "GETPOSITIONY"},
    {"Canvas", "GETWIDTH"},
    {"Canvas", "RECREATE"},
    {"EditBox", "ENABLENL"},
    {"EditBox", "SETCOLOR"},
    {"EditBox", "SETCURSORPOS"},
    {"EditBox", "SETREADONLY"},
    {"EditBox", "SETRECT"},
    {"Font", "GETHEIGHT"},
    {"Image", "GETPRIORITY"},
    {"Image", "MERGEALPHA2"},
    {"Image", "REPLACECOLOR"},
    {"Joystick", "ISLEFT"},
    {"Joystick", "ISRIGHT"},
    {"Keyboard", "GETLATESTKEYS"},
    {"Mouse", "ISLBUTTONDOWN"},
    {"Mouse", "ISRBUTTONDOWN"},
    {"Mouse", "LOCKACTIVECURSOR"},
    {"Mouse", "SETACTIVERECT"},
    {"NetClient", "SENDVARIABLE"},
    {"NetClient", "SENDTEXT"},
    {"NetClient", "SENDBEHAVIOUR"},
    {"NetClient", "GETLATESTTEXT"},
    {"NetServer", "GETLOGGEDPLAYERNAME"},
    {"NetServer", "GETPLAYERNAME"},
    {"NetServer", "GETPLAYERSNO"},
    {"NetServer", "SENDVARIABLE"},
    {"NetServer", "SENDTEXT"},
    {"NetServer", "SENDBEHAVIOUR"},
    {"NetServer", "GETLATESTTEXT"},
    {"", "OVERIDESIGNALS"},
    {"", "REMOVEALLBEHAVIOURS"},
    {"", "REMOVEBEHAVIOURFORCE"},
    {"Scene", "RESUMESEQONLY"},
    {"Scroll", "INVALIDATE"},
    {"Scroll", "MOVE"},
    {"Text", "GETNUMWORDS"},
    {"Text", "GETWORDAT"},
    {"Text", "GETWORDATXY"},
    {"Text", "GETWORDPOSX"},
    {"Text", "GETWORDPOSY"},
    {"Text", "GETWORDWIDTH"},
    {"Text", "INVALIDATE"},
    {"Text", "SEARCH"},
    {"Text", "SETFONT"},
    {"Text", "SETWORDCOLOR"},
};
}

bool runnerLacksRic(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    for (const Lack& l : kLacks) {
        if (m != l.name) continue;
        if (!*l.runner) return true;
        if (runner && std::strcmp(runner, l.runner) == 0) return true;
    }
    return false;
}

}
