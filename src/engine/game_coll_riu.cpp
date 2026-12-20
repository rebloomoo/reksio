// riu's values for the fields the coll group's files read (RiU-piklib71/PIKLIB71.dll, read with rea ghidra). core's game_riu.cpp builds the riu row and calls applyRiuColl on it
#include "engine/game_coll_riu.h"

#include "engine/game.h"
#include "engine/game_coll_ric.h"
#include "engine/runners_riwc_ric.h"
#include "objects/collections.h"
#include "objects/database.h"
#include "objects/variable.h"
#include "objects/vector.h"
#include "script/methodids.h"
#include "script/value.h"

#include <cstring>

namespace bloomoo::engine {

bool runnerOverrideRiuColl(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                           script::Value& out) {
    // CMC_Variable_Runner::run 0x1007aab0: one handler per case, PIKLIB71's own (variable_riu.cpp) or the riwc / ric
    // bodies it shares (power 0x10078a20, arcTan 0x10078be0, arcTanEX 0x10078c40 with the double 57.29577950560105
    // [0x100b6e90], sind 0x10078d20, cosd 0x10078d80)
    if (auto* v = dynamic_cast<objects::Variable*>(&o))
        return variableCallRiu(*v, m, a, out) || variableCallRiwcRic(*v, m, a, out);
    // CMC_Array_Runner::run 0x100389b0: get and the misspelt names (collections_riu.cpp), changeAt as ric's, insertAt and
    // removeAt as riwc's and ric's
    if (auto* arr = dynamic_cast<objects::Array*>(&o)) return arrayCallRiu(*arr, ctx, m, a, out) || arrayCallRic(*arr, m, a, out);
    // CMC_Vector_Runner::run 0x1007c1c0: the old runner, vectors by name (vector_riu.cpp)
    if (auto* vec = dynamic_cast<objects::Vector*>(&o)) return vectorCallRiu(*vec, ctx, m, a, out);
    return false;
}

namespace {
struct Lack {
    const char* runner;
    const char* name;
};
// every coll runner table of PIKLIB71 (the census read with rea ghidra) against the names
// the port's handlers take (the N, W, WC and C tables): CMC_Array_Runner::prepareMthHashSet 0x1003a170 (its PREV and
// ADDCLONES are misspelt PREF and ADDCOLNES, collections_riu.cpp), CMC_Button_Runner 0x10043710, CMC_Groupped_Runner
// 0x10051a50, CMC_System_Runner 0x10070ec0 (GETDATE .. GETSYSTEMTIME, no GETHOUR), CMC_Variable_Runner 0x10078f40 (no
// name for run's case 3, clear). CMC_Timer_Runner::run 0x10076fd0 compares the name itself: ENABLE, DISABLE, GETTICKS,
// RESET, SET, SETELAPSE, the rest to CMC_Runner::run(CXString) 0x10061ac0. CMC_Rand_Runner 0x10060df0 lacks nothing.
// CMC_Vector_Runner 0x1007c340 (strings read with rea read-bytes)
const Lack kLacksRiuColl[] = {
    {"Array", "ADDCLONES"},     {"Array", "COMPARE"},       {"Array", "COPYTO"},
    {"Array", "FILL"},          {"Array", "FINDALL"},       {"Array", "MAXD"},
    {"Array", "MIND"},          {"Array", "PREV"},          {"Array", "RANDOMFILL"},
    {"Array", "ROTATELEFT"},    {"Array", "ROTATERIGHT"},   {"Array", "SENDONCHANGE"},
    {"Array", "SHIFTLEFT"},     {"Array", "SHIFTRIGHT"},    {"Array", "SORTMANY"},
    {"Array", "SWAP"},          {"Button", "GETONCLICK"},   {"Button", "GETONMOVE"},
    {"Button", "GETSTD"},       {"Button", "SYN"},          {"Groupped", "CONTAINS"},
    {"Groupped", "GETNAMEATMARKER"},
    {"System", "COPYFILE"},     {"System", "CREATEDIR"},    {"System", "DELAY"},
    {"System", "GETCMDLINEPARAMETER"},                      {"System", "GETCOMMANDLINE"},
    {"System", "GETFOLDERLOCATION"},                        {"System", "GETHOUR"},
    {"System", "GETMHZ"},       {"System", "GETPRODUCTPATH"}, {"System", "GETROOTPATH"},
    {"System", "GETUSERNAME"},  {"System", "INSTALL"},      {"System", "ISCMDLINEPARAMETER"},
    {"System", "ISFILEEXIST"},  {"System", "MINIMIZE"},     {"System", "UNINSTALL"},
    {"Timer", "PAUSE"},         {"Timer", "RESUME"},
    {"Variable", "CLEAR"},      {"Variable", "COPYFILE"},   {"Variable", "CUT"},
    {"Variable", "FIND"},       {"Variable", "INSERTAT"},   {"Variable", "ISUPPERLETTER"},
    {"Variable", "LOG"},        {"Variable", "LOWER"},      {"Variable", "RANDOM"},
    {"Variable", "REPLACE"},    {"Variable", "REPLACEAT"},  {"Variable", "ROUND"},
    {"Variable", "SGN"},        {"Variable", "UPPER"},
    // CMC_Vector_Runner::prepareMthHashSet 0x1007c340: ADD .. ASSIGN (ids 1 .. 0xc), no SUB and no NEG
    {"Vector", "NEG"},          {"Vector", "SUB"},
};
}

bool runnerLacksRiuColl(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    if (!runner) return false;
    for (const Lack& l : kLacksRiuColl)
        if (m == l.name && std::strcmp(runner, l.runner) == 0) return true;
    return false;
}

void applyRiuColl(GameProfile& g) {
    g.runnerOverrideColl = runnerOverrideRiuColl;
    // CMC_Timer(window, scene, element) 0x10076900, enable 0x10076f20, set 0x10076f70
    g.timerNoEnabledProp = true;
    g.timerEnableAlways = true;
    g.timerSetWritesTicks = true;
    g.timerSetClearsTicks = false;
    // CMC_Array: no SENDONCHANGE, no ONCHANGED, no onChanged (ctor 0x100370f0, getBehavioursList 0x1007b810)
    g.arrayNoOnChanged = true;
    // CMC_Double::store 0x10048fb0 / restore 0x10048fe0: the double's 8 bytes (CXArchive 0x1000ee30 / 0x1000ecb0)
    g.archiveDoubleRaw = true;
    g.archiveDoubleIn = nullptr;
    g.archiveDoubleOut = nullptr;
    // CMC_Variable(scene, element, type) 0x10077af0: +0x3c TOINI, +0x3d NETNOTIFY alone; onChange 0x10078220: the
    // NETSERVER's +0x40 +0x1c (started) or the NETCLIENT's +0x40 +0x6c (connected), neither object tested for null, the
    // shape of ric's (variable_ric.cpp)
    g.varNetNotifyOnly = true;
    g.variableNetNotify = variableNetNotifyRic;
    // CMC_Double::convert 0x10048970: _ftol, no round (riwc's and ric's)
    g.doubleToInt = doubleToIntRiwcRic;
    // CMC_Double setValue / convert / swap 0x10048c90 / 0x10048970 / 0x10048b20: a NaN tests as equal (game.h)
    g.doubleC3Only = true;
    // CXArray::insertAt 0x100a5ef0 (xvalues_riu.cpp)
    g.xarrayInsertAt = xarrayInsertAtRiu;
    // CMC_Array's list a CXVector (ctor 0x100370f0 -> CXVector::CXVector 0x100a61e0), CMC_Groupped's too (0x10050da0):
    // removeAll 0x100a6440 clears the counted slots
    g.arrayList = ListKind::CXVectorClear;
    g.groupList = ListKind::CXVectorClear;
    // CXRect::sub 0x10089d60 (xvalues_riu.cpp)
    g.xrectSub = xrectSubRiu;
    // CMC_System_Runner has no GETFOLDERLOCATION, GETPRODUCTPATH, GETROOTPATH (runnerLacksRiuColl)
    g.folderLocation = nullptr;
    g.productPath = nullptr;
    g.rootPath = nullptr;
    // no COPYFILE on a riu variable (runnerLacksRiuColl); PIKLIB71 has no CMC_Database (no export of the class): the
    // field keeps rikn's for a row that needs one
    g.copyFileMakesDirs = false;
    g.databaseAddName = objects::parameterStringName;
    // CButton::Set(CGraphicsObject*, void*, bool) 0x10012660: no alpha flag, the accent only with a graphic; CMC_Mouse_
    // Runner::move 0x10059f80: riwc's 0x10083050 (getPosX twice)
    g.buttonSetNoAlpha = true;
    g.buttonSetAccentNeedsGfx = true;
    g.mouseMoveTwiceX = true;
}

}
