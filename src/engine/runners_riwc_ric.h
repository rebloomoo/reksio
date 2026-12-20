#pragma once
// the handlers and conversions riwc's (RiWC-Patched/BlooMooDLL.dll) and ric's (RiC-Patched/PIKLIB8.dll) dlls share,
// where both differ from the rikn / rikwa dlls the rest of the shared code follows. both are the vc6 builds of 2004.
// each call handler gives true when
// it took the call, false to leave it to the shared handler
#include <cstdint>
#include <string>
#include <vector>

namespace bloomoo::script {
struct Value;
class Args;
struct Ctx;
}
namespace bloomoo::objects::x87 {
struct DD;
}
namespace bloomoo::objects {
class Variable;
class Array;
class Mouse;
class Button;
class Database;
}

namespace bloomoo::engine {

struct XArraySlots;

// variable_riwc_ric.cpp: CMC_Variable_Runner power, sqrt, sgn, arcTan, upper, sind, cosd, arcTanEX, clamp (DOUBLE), get,
// length (riwc 0x100b79a0.., ric 0x100af230.., the same bodies)
bool variableCallRiwcRic(objects::Variable& v, const std::string& m, script::Args& a, script::Value& out);
// variable_riwc_ric.cpp: the x87's fsin / fcos on a register (64 bits out, no crt)
objects::x87::DD fsinFcos(double x, bool cos);
// variable_riwc_ric.cpp: the fsqrt instruction at the precision in force
double fsqrtRiwcRic(double v);
// variable_riwc_ric.cpp: length's INTEGER / DOUBLE body (riwc 0x100b7c90, ric 0x100af520; riu 0x10078b50 for every
// type): y * y to a float, x * x, fadd, fsqrt, the double to the object and the result. fn names a missing argument
void lengthRiwcRic(objects::Variable& v, script::Args& a, script::Value& out, const char* fn);
// collections_riwc_ric.cpp: CMC_Array_Runner insertAt, removeAt, mind (riwc 0x1004aff0 / 0x1004b040 / 0x1004be90, ric
// inlined in run 0x10044880)
bool arrayCallRiwcRic(objects::Array& arr, const std::string& m, script::Args& a, script::Value& out);
// runners_riwc_ric.cpp: CMC_Mouse_Runner move (riwc 0x10083050, ric 0x1007d530), CMC_Button_Runner setStd (riwc
// 0x10059560, ric 0x100540f0)
bool mouseCallRiwcRic(objects::Mouse& mo, const std::string& m, script::Args& a, script::Value& out);
bool buttonCallRiwcRic(objects::Button& b, script::Ctx& ctx, const std::string& m, script::Args& a,
                   script::Value& out);
// runners_riwc_ric.cpp: CMC_Database::select (riwc 0x10064840, ric 0x1005f6a0), CMC_Double::convert to an INTEGER (riwc
// 0x100674c0, ric 0x100622e0), CMC_Variable::resolve's number test (riwc 0x100b5f50, ric 0x100ad850)
void databaseSelectRiwcRic(objects::Database& db, int i);
int doubleToIntRiwcRic(double d);
bool literalIsNumberRiwcRic(const std::string& text);
// xvalues_riwc_ric.cpp: CXArray::insertAt (riwc 0x100eb020, ric 0x100e24d0)
void xarrayInsertAtRiwcRic(XArraySlots& a, int32_t i, void* p);

}
