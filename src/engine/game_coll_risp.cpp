// risp-coll's fields of risp's row: what PIKLib61.dll (RiSP-piklib61) does in the files risp-coll owns, read with rea
// ghidra against the twins. risp-core's game_risp.cpp calls
// applyRispColl on the row
#include "engine/game_coll_risp.h"
#include "script/interp_risp.h"

#include "engine/game.h"
#include "engine/game_coll_riu.h"
#include "engine/runners_riwc_ric.h"
#include "objects/collections.h"
#include "objects/object.h"
#include "objects/variable.h"
#include "script/interp.h"
#include "script/value.h"

#include <algorithm>

namespace bloomoo::engine {

using objects::Object;
using script::Value;

namespace {
// the names each run compares, in its order (strings by Ghidra's s_ symbols and the
// DAT_ literals read with rea read_bytes). CMC_Integer / String / Bool / Double share CMC_Variable_Runner 0x100410f0
const std::vector<std::string> kVariable = {"SET", "SWITCH", "CLEAR", "INC", "DEC", "ADD", "MUL", "RESETINI", "SETDEFAULT"};
// CMC_Array_Runner::run 0x10029ab0
const std::vector<std::string> kArray = {"ADD", "GETSIZE", "INSERTAT", "REMOVEAT", "CHANGEAT", "REMOVEALL", "GET"};
// CMC_Groupped_Runner::run 0x10032280 (the rest goes to every member, not to CMC_Runner::run)
const std::vector<std::string> kGroup = {"ADD", "ADDCLONE", "REMOVE", "REMOVEALL", "GETSIZE", "GETNAME"};
// CMC_Timer_Runner::run 0x100405b0
const std::vector<std::string> kTimer = {"ENABLE", "DISABLE", "GETTICKS", "RESET", "SET"};
// CMC_System_Runner::run 0x1003e310
const std::vector<std::string> kSystem = {"GETDATE",  "GETDATESTRING", "GETDAY",        "GETDAYOFWEEK",
                                          "GETDAYOFWEEKSTRING", "GETMONTH", "GETMONTHSTRING", "GETYEAR",
                                          "GETTIMESTRING", "GETHOUR", "GETMINUTES", "GETSECONDS"};
// CMC_Button_Runner::run 0x1002d230 (its handlers are CButton's: SetActiveRect, the vt 0x28 enable, +0xd1 dragging,
// vt 0x70, Accent, Set, SetOnMove, SetOnClick; the button's own code, risp-btn's rows)
const std::vector<std::string> kButton = {"SETRECT", "ENABLE", "DISABLE", "ENABLEDRAGGING", "DISABLEDRAGGING",
                                          "DISABLEBUTVISIBLE", "ACCENT", "SETSTD", "SETONMOVE", "SETONCLICK"};
// CMC_Rand_Runner::run 0x10037b80
const std::vector<std::string> kRand = {"GET", "GETPLENTY"};

bool has(const std::vector<std::string>& t, const std::string& m) { return std::find(t.begin(), t.end(), m) != t.end(); }
}

const std::vector<std::string>* runnerNamesRispColl(int type) {
    switch (type) {
    case objects::TInteger:
    case objects::TString:
    case objects::TBool:
    case objects::TDouble:
    case objects::TVariable: return &kVariable;
    case objects::TArray: return &kArray;
    case objects::TGroup: return &kGroup;
    case objects::TTimer: return &kTimer;
    case objects::TSystem: return &kSystem;
    case objects::TRandom: return &kRand;
    case objects::TButton: return &kButton;
    default: return nullptr;
    }
}

bool runnerHasRispColl(int type, const std::string& m) {
    const std::vector<std::string>* t = runnerNamesRispColl(type);
    return t && has(*t, m);
}

bool runnerOverrideRispColl(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    out = {};
    if (auto* v = dynamic_cast<objects::Variable*>(&o)) return variableCallRisp(*v, ctx, m, a, out);
    if (auto* arr = dynamic_cast<objects::Array*>(&o)) return arrayCallRisp(*arr, ctx, m, a, out);
    if (auto* grp = dynamic_cast<objects::Group*>(&o)) return groupCallRisp(*grp, ctx, m, a, out);
    switch (o.type()) {
    case objects::TRandom: return randCallRisp(o, ctx, m, a, out);
    case objects::TSystem:
        if (systemCallRisp(o, ctx, m, a, out)) return true;
        [[fallthrough]];
    case objects::TTimer:
    case objects::TButton:
        // the table's names are the shared handlers with risp's fields (timer: applyRispColl below; system: the
        // integer getters equal U7 / C / WC / N / W; the string ones and GETDAYOFWEEK are systemCallRisp's); the rest
        // to CMC_Runner::run
        if (runnerHasRispColl(o.type(), m)) return false;
        script::runnerRunRisp(o, ctx, m, a);
        return true;
    default: return false;
    }
}

void applyRispColl(GameProfile& g) {
    // the runner slot (risp-int): VARIABLE, ARRAY, GROUP, RAND, SYSTEM, TIMER and BUTTON by 6.1's tables
    g.runnerOverrideColl = runnerOverrideRispColl;
    g.runnerRisp[5] = runnerOverrideRispColl;
    g.variableOnChange = variableOnChangeRisp;
    // CMC_Variable::getBehavioursList 0x10040dc0: onInit, onDone, onSignal, onChanged, onBrutalChanged
    g.variableNoNetChange = true;
    // CMC_Timer(window, scene, element) 0x10040160: +0x50 set to 1, ELAPSE and TICKS read, no ENABLED; enable
    // 0x100404f0: no test, +0x54 = 0, +0x50 = 1, CXTimer::reset; set 0x10040530: CXTimer::reset, the argument into
    // the tick counter +0x54 (TICKS, +0x58, kept)
    g.timerNoEnabledProp = true;
    g.timerEnableAlways = true;
    g.timerSetWritesTicks = true;
    g.timerSetClearsTicks = false;
    // CMC_Array: getBehavioursList 0x10029760 has ONINIT, ONDONE, ONSIGNAL only; no mutator signals a change
    g.arrayNoOnChanged = true;
    // CMC_Double::convert 0x1002f820 case 1: _ftol (the import), no round, as riwc's / ric's / riu's
    g.doubleToInt = doubleToIntRiwcRic;
    // CMC_Double setValue / convert / swap 0x1002fbd0 / 0x1002f820 / 0x1002fa70: a NaN tests as equal (game.h)
    g.doubleC3Only = true;
    // CMC_Variable(scene, element, type) 0x10040b80 reads TOINI only (+0x48); onChange 0x10040ef0 has no net part
    // (variableOnChange takes the whole onChange)
    g.varNetNotifyOnly = true;
    // CMC_System_Runner has no GETFOLDERLOCATION, GETPRODUCTPATH, GETROOTPATH (kSystem)
    g.folderLocation = nullptr;
    g.productPath = nullptr;
    g.rootPath = nullptr;
    // CXArchive::operator<<(CXString) 0x1000e200: one length byte
    g.archiveStringLenByte = true;
    // CXRect::sub 0x1004b460: riu's cases with IsInRect 0x1004b1e0 inclusive and IsEmpty 0x1004b230 on Common; the
    // decompile (checked against the listing block by block) gives riu's pieces for every pair of rects with
    // coordinates 0..7 (16777216 pairs)
    g.xrectSub = xrectSubRiu;
    // CXArray::insertAt 0x10063d60: getRealPosition, then riu's body (grow for the count); CResourcesManager::insertAt
    // 0x1004da30: a CXPair of the lowered name, none for an empty one
    g.xarrayInsertAt = xarrayInsertAtRisp;
    // CMC_Array's list a CXVector (ctor 0x10029630 -> CXVector::CXVector 0x10064080), CMC_Groupped's too (0x10031ff0):
    // removeAll 0x10064340 clears the counted slots, insertAt 0x10064240 / removeAt 0x10064300 take -1 as count - 1
    g.arrayList = ListKind::CXVectorRisp;
    g.groupList = ListKind::CXVectorRisp;
    g.resourcesInsertAt = resourcesInsertAtRisp;
}

}
