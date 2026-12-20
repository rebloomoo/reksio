// ric's values for the fields the coll group's files read (RiC-Patched/PIKLIB8.dll, read with rea ghidra). riccore builds the ric row and calls applyRicColl on it
#include "engine/game_coll_ric.h"

#include "engine/game.h"
#include "engine/runners_riwc_ric.h"
#include "objects/archive_riwc_ric.h"
#include "objects/collections.h"
#include "objects/database.h"
#include "objects/variable.h"
#include "script/methodids.h"
#include "script/value.h"

#include <cstring>

namespace bloomoo::engine {

bool runnerOverrideRicColl(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                           script::Value& out) {
    // CMC_Variable_Runner::run 0x100b2bf0 inlines the handlers riwc's run calls, the same bodies (variable_riwc_ric.cpp)
    if (auto* v = dynamic_cast<objects::Variable*>(&o)) return variableCallRiwcRic(*v, m, a, out);
    if (auto* arr = dynamic_cast<objects::Array*>(&o)) return arrayCallRic(*arr, m, a, out);
    return false;
}

namespace {
struct Lack {
    const char* runner;
    const char* name;
};
// the coll group's runners (ARRAY, GROUP, SYSTEM, VARIABLE; the TIMER, DATABASE, RAND, MULTIARRAY and SEQUENCE tables
// are riwc's and lack nothing): CMC_Array_Runner::prepareMthHashSet 0x10046c90 (no FILL, RANDOMFILL, and no COPYTO,
// which riwc's 0x1004c820 has), CMC_Groupped_Runner 0x100708b0 (no CONTAINS), CMC_System_Runner 0x100a7160 (the 16
// names GETDATE .. COPYFILE only), CMC_Variable_Runner 0x100b02b0 (no LOG, LOWER)
const Lack kLacksRicColl[] = {
    {"Array", "COPYTO"},
    {"Array", "FILL"},
    {"Array", "RANDOMFILL"},
    {"Groupped", "CONTAINS"},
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
    {"Variable", "LOG"},
    {"Variable", "LOWER"},
};
}

bool runnerLacksRicColl(int type, const std::string& m) {
    const char* runner = script::runnerName(type);
    if (!runner) return false;
    for (const Lack& l : kLacksRicColl)
        if (m == l.name && std::strcmp(runner, l.runner) == 0) return true;
    return false;
}

void applyRicColl(GameProfile& g) {
    // CMC_Timer::set 0x100acda0: CXTimer::reset, then the argument into +0x54, the tick counter (enable 0x100acd10
    // clears it, onTimer 0x100acbb0 counts it at the notificator's +0xc); the limit +0x58 kept
    g.timerSetClearsTicks = false;
    g.timerSetWritesTicks = true;
    // CMC_Database_Runner::add 0x1005fbf0: rikn's 0x10051220, the parameter's name (ric-core)
    g.databaseAddName = objects::parameterStringName;
    // CMC_Database::select 0x1005f6a0, next 0x1005f6d0 and prev 0x1005f700 inlining it: riwc's, no bounds
    g.databaseSelect = databaseSelectRiwcRic;
    // CMC_Double::convert 0x100622e0: _ftol, no round
    g.doubleToInt = doubleToIntRiwcRic;
    // CMC_Double setValue / convert / swap 0x100625d0 / 0x100622e0 / 0x10062490: a NaN tests as equal (game.h)
    g.doubleC3Only = true;
    // CMC_Variable::resolve 0x100ad850: the first character only (ric-scene)
    g.literalIsNumber = literalIsNumberRiwcRic;
    // CMC_Variable_Runner::copyFile 0x100b29f0: CopyFileA, no MakeSureDirectoryPathExists
    g.copyFileMakesDirs = false;
    // CMC_System_Runner has none of GETFOLDERLOCATION, GETPRODUCTPATH, GETROOTPATH (runnerLacksRicColl)
    g.folderLocation = nullptr;
    g.productPath = nullptr;
    g.rootPath = nullptr;
    // CXArchive >> double 0x10010e30 (fild * 0.001) / << double 0x10010fc0 (fmul 1000.0 [0x10108ae0], _ftol)
    g.archiveDoubleIn = objects::archiveDoubleInRiwcRic;
    g.archiveDoubleOut = objects::archiveDoubleOutRiwcRic;
    // CXArray::insertAt 0x100e24d0: riwc's
    g.xarrayInsertAt = xarrayInsertAtRiwcRic;
    // CMC_Array's list a CXVector (ctor 0x100416f0 -> CXVector::CXVector 0x100e2f20), removeAll 0x100e3170 the count
    // only; CMC_Groupped's the same (ctor 0x1006f9f0)
    g.arrayList = ListKind::CXVectorKeep;
    g.groupList = ListKind::CXVectorKeep;
    // CMC_MultiArray::getIndex 0x1007f3a0 / get 0x1007ef70 / getCoords 0x1007ef10: the second size
    g.multiArrayStrideSecond = true;
    // CMultimediaSequenceCreator ctor 0x100bf5c0: riwc's, +0x14 never stored
    g.seqCreatorFlagUnset = true;
    g.runnerOverrideColl = runnerOverrideRicColl;
    g.varNetNotifyOnly = true;
    g.variableNetNotify = variableNetNotifyRic;
    g.multiArraySafeGet = multiArraySafeGetRic;
    g.seqPanDivisor = 400;
    g.seqSpeakingStopNoUnstarted = true;
    g.seqSpeakingFinishStopNotifies = true;
}

}
