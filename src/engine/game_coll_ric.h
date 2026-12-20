#pragma once
// ric's handlers of the coll group (RiC-Patched/PIKLIB8.dll, the coll rows). each call
// handler gives true when it took the call
#include <string>
#include <vector>

namespace bloomoo::script {
struct Value;
class Args;
struct Ctx;
}
namespace bloomoo::objects {
class Object;
class Variable;
class Array;
}

namespace bloomoo::engine {

struct GameProfile;

// game_coll_ric.cpp: ric's values of the fields the coll group's code reads (riccore calls it for the ric row)
void applyRicColl(GameProfile& g);
// game_coll_ric.cpp: GameProfile::runnerOverrideColl for ric: VARIABLE through variableCallRiwcRic, ARRAY through
// arrayCallRic
bool runnerOverrideRicColl(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                           script::Value& out);
// game_coll_ric.cpp: the names the coll group's runner tables lack in ric (prepareMthHashSet): riwc's for the same
// runners and ARRAY COPYTO. for riccore's runnerLacks
bool runnerLacksRicColl(int type, const std::string& m);
// collections_ric.cpp: CMC_Array_Runner changeAt 0x10045570, get 0x100455e0, then collections_riwc_ric.cpp
bool arrayCallRic(objects::Array& arr, const std::string& m, script::Args& a, script::Value& out);
// collections_ric.cpp: CMC_MultiArray_Runner::safeGet 0x1007f9b0 of a set cell
script::Value multiArraySafeGetRic(const script::Value& cell);
// variable_ric.cpp: CMC_Variable::onChange 0x100ae510's NETNOTIFY part
void variableNetNotifyRic(objects::Variable& v);

}
