#pragma once
// risp's handlers of the coll group (RiSP-piklib61/PIKLib61.dll, the coll rows). 6.1's runners compare the method name with equalsIgnoreCase, one if / else chain per runner, and a name
// no compare takes goes to CMC_Runner::run 0x10037f60 (SEND, ADDTOGROUP, ADDTOARRAY, else nothing, null). each call
// handler gives true when it took the call
#include <cstdint>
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
class Group;
}

namespace bloomoo::engine {

struct GameProfile;
struct XArraySlots;
struct ResourceEntry;
struct ResourcesManager;

// game_coll_risp.cpp: risp's values of the fields the coll group's code reads (game_risp.cpp calls it)
void applyRispColl(GameProfile& g);
// game_coll_risp.cpp: GameProfile::runnerRisp[5] for risp: the VARIABLE, ARRAY, GROUP, TIMER, SYSTEM, RAND and
// BUTTON runners by 6.1's name tables; a name of the table the shared code does the same for is left to it (false)
bool runnerOverrideRispColl(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                            script::Value& out);
// game_coll_risp.cpp: the method names 6.1's coll runners compare, in their order (the census's runner tables), and
// whether a name is in one. type is the port's object type (TVariable .. ); false for a type the group does not own
const std::vector<std::string>* runnerNamesRispColl(int type);
bool runnerHasRispColl(int type, const std::string& m);
// variable_risp.cpp: CMC_Variable_Runner::run 0x100410f0 (every name of its table; the result is the variable itself)
bool variableCallRisp(objects::Variable& v, script::Ctx& ctx, const std::string& m, script::Args& a,
                      script::Value& out);
// variable_risp.cpp: CMC_Variable::onChange 0x10040ef0 (GameProfile::variableOnChange)
void variableOnChangeRisp(objects::Variable& v, bool changed, bool tail);
// collections_risp.cpp: CMC_Array_Runner::run 0x10029ab0 and CMC_Groupped_Runner::run 0x10032280
bool arrayCallRisp(objects::Array& arr, script::Ctx& ctx, const std::string& m, script::Args& a,
                   script::Value& out);
bool groupCallRisp(objects::Group& grp, script::Ctx& ctx, const std::string& m, script::Args& a,
                   script::Value& out);
// system_risp.cpp: CMC_System_Runner::run 0x1003e310's GETDATESTRING, GETDAYOFWEEK, GETTIMESTRING (getDateString
// 0x1003dd40, getDayOfWeek 0x1003de00, getTimeString 0x1003e230); false for any other name
bool systemCallRisp(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                    script::Value& out);
// xvalues_risp.cpp: CXArray::insertAt 0x10063d60 (GameProfile::xarrayInsertAt) and CResourcesManager::insertAt
// 0x1004da30 (GameProfile::resourcesInsertAt)
void xarrayInsertAtRisp(XArraySlots& a, int32_t i, void* p);
ResourceEntry* resourcesInsertAtRisp(ResourcesManager& m, const std::string& resolverName, void* resolver, int32_t i);
// rand_risp.cpp: CMC_Rand_Runner::run 0x10037b80
bool randCallRisp(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                  script::Value& out);

}
