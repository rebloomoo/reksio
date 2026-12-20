// the method names rikn's or rikwa's runner tables have and riwc's do not: every prepareMthHashSet of
// RiWC-Patched/BlooMooDLL.dll, its CMC_Runner's included, read with rea ghidra against both other dlls'. the ids of a
// name all three have are the same everywhere. riwc's own names (APPLICATION NEEDSUPGRADE, UPGRADE) are not here
#include "engine/game_riwc.h"
#include "script/methodids.h"

#include <cstring>

namespace bloomoo::engine {

namespace {
struct Lack {
    const char* runner;  // the runner's table, as methodids.cpp names it; "" is CMC_Runner's, every type's
    const char* name;
};
// CMC_Runner::prepareMthHashSet 0x100983d0 and run 0x10099130: no 0x6c, no 0x6d
const Lack kLacks[] = {
    {"", "REMOVEBEHAVIOURFORCE"},
    {"", "OVERIDESIGNALS"},
    {"Animo", "GETENDX"},
    {"Animo", "GETENDY"},
    {"Animo", "GETEVENTNUMBER"},
    {"Animo", "GETFPS"},
    {"Animo", "REPLACECOLOR"},
    {"Animo", "ROTATERZ"},
    {"Application", "GETPLAYER"},
    {"Application", "RELOAD"},
    {"Application", "STARTDRAGGINGWINDOW"},
    {"Application", "STOPDRAGGINGWINDOW"},
    {"Array", "FILL"},
    {"Array", "RANDOMFILL"},
    {"Button", "SYN"},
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
    {"EditBox", "SETREADONLY"},
    {"EditBox", "SETRECT"},
    {"Font", "GETHEIGHT"},
    {"Groupped", "CONTAINS"},
    {"Image", "GETPRIORITY"},
    {"Image", "REPLACECOLOR"},
    {"Mouse", "ISLBUTTONDOWN"},
    {"Mouse", "ISRBUTTONDOWN"},
    {"Mouse", "SETACTIVERECT"},
    {"Scroll", "INVALIDATE"},
    {"Scroll", "MOVE"},
    {"System", "CREATEDIR"},
    {"System", "GETCMDLINEPARAMETER"},
    {"System", "GETCOMMANDLINE"},
    {"System", "GETFOLDERLOCATION"},
    {"System", "GETPRODUCTPATH"},
    {"System", "GETROOTPATH"},
    {"System", "GETUSERNAME"},
    {"System", "INSTALL"},
    {"System", "ISCMDLINEPARAMETER"},
    {"System", "ISFILEEXIST"},
    {"System", "MINIMIZE"},
    {"System", "UNINSTALL"},
    {"Text", "GETNUMWORDS"},
    {"Text", "GETWORDAT"},
    {"Text", "GETWORDATXY"},
    {"Text", "GETWORDPOSX"},
    {"Text", "GETWORDPOSY"},
    {"Text", "GETWORDWIDTH"},
    {"Text", "INVALIDATE"},
    {"Text", "SEARCH"},
    {"Text", "SETWORDCOLOR"},
    {"Variable", "LOG"},
    {"Variable", "LOWER"},
};
}

bool runnerLacksRiwc(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    for (const Lack& l : kLacks) {
        if (m != l.name) continue;
        if (!*l.runner) return true;
        if (runner && std::strcmp(runner, l.runner) == 0) return true;
    }
    return false;
}

}
