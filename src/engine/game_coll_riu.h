#pragma once
// riu's handlers of the coll group (RiU-piklib71/PIKLIB71.dll, the coll rows). each call handler gives true when it took the call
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
class Vector;
}

namespace bloomoo::engine {

struct GameProfile;
struct XArraySlots;
struct XRect;

// game_coll_riu.cpp: riu's values of the fields the coll group's code reads (core's game_riu.cpp calls it)
void applyRiuColl(GameProfile& g);
// game_coll_riu.cpp: GameProfile::runnerOverrideColl for riu: VARIABLE through variableCallRiu, then the riwc / ric
// bodies PIKLIB71 shares (variableCallRiwcRic); ARRAY through arrayCallRiu, then ric's (arrayCallRic)
bool runnerOverrideRiuColl(objects::Object& o, script::Ctx& ctx, const std::string& m, script::Args& a,
                           script::Value& out);
// game_coll_riu.cpp: the names the port's tables have and PIKLIB71's ARRAY, BUTTON, GROUP, SYSTEM, TIMER and VARIABLE
// runners lack (prepareMthHashSet, TIMER's run(CXString)). for core's runnerLacks of the riu row
bool runnerLacksRiuColl(int type, const std::string& m);
// variable_riu.cpp: CMC_Variable_Runner set, get, sub, not, sqrt, clamp, length of PIKLIB71 (0x10078690 ..)
bool variableCallRiu(objects::Variable& v, const std::string& m, script::Args& a, script::Value& out);
// collections_riu.cpp: CMC_Array_Runner get 0x10039080 (CMC_Array::get 0x10037200 unchecked) and the two misspelt
// names of the table 0x1003a170, PREF (prev) and ADDCOLNES (addClones)
bool arrayCallRiu(objects::Array& arr, script::Ctx& ctx, const std::string& m, script::Args& a,
                  script::Value& out);
// vector_riu.cpp: CMC_Vector_Runner::run 0x1007c1c0 of PIKLIB71 (ADD .. ASSIGN, the vector arguments by name)
bool vectorCallRiu(objects::Vector& vec, script::Ctx& ctx, const std::string& m, script::Args& a,
                   script::Value& out);
// xvalues_riu.cpp: CXArray::insertAt 0x100a5ef0 / CXVector::insertAt 0x100a6350
void xarrayInsertAtRiu(XArraySlots& a, int32_t i, void* p);
// xvalues_riu.cpp: CXRect::IsInRect 0x10089ae0 (right and bottom inside) and CXRect::sub 0x10089d60
bool xrectIsInRectRiu(const XRect& q, int32_t x, int32_t y);
std::vector<XRect> xrectSubRiu(const XRect& s, const XRect& o);

}
