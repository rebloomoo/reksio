// risp's CMC_Rand_Runner::run 0x10037b80 (RiSP-piklib61/PIKLib61.dll, read with rea ghidra, decompile and instruction
// listing): GET and GETPLENTY, the rest to CMC_Runner::run 0x10037f60
#include "script/interp_risp.h"
#include "engine/game_coll_risp.h"
#include "engine/random.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "script/interp.h"

namespace bloomoo::engine {

using objects::Object;
using script::Value;

bool randCallRisp(Object& o, script::Ctx& ctx, const std::string& m, script::Args& a, Value& out) {
    out = {};
    if (m == "GET") {
        // no parameter: null. one: CXRandom::random(getParameterInteger(0)) 0x1004a7f0; more: random(p0, p1)
        // 0x1004a810. a result of -1 gives null, any other a new CMC_Integer("") of it
        if (a.empty()) return true;
        const int p0 = a[0].toInt();
        const int r = a.size() == 1 ? random(p0) : random(p0, a[1].toInt());
        if (r != -1) out = Value::ofInt(r);
        return true;
    }
    if (m == "GETPLENTY") {
        // getParameterString(0) and CMC_Scene::getObject, getParameterInteger(1, 2, 3), getParameterBool(4), none
        // counted; CXRandom::random_vector(p2, p3, p1, p4) 0x1004a830; for i < p1 a new CMC_Integer("") of slot i
        // through the target's vt 0x40 (CMC_Array::add: a clone), then deleted. null. the target is not tested: none,
        // or another type than ARRAY (vt 0x40 is not add there: CMC_Variable's clear, CMC_Object's addBehaviour slot
        // of others, called with one argument more than it takes) are the dll's crash
        if (a.size() < 5) {
            if (objects::strictMode()) objects::strictCrash("CMC_Rand_Runner::run 0x10037d03 (getPlenty: a null parameter)");
            return true;
        }
        // CMC_Scene::getObject 0x10038c90 of the runner's scene (+0x18): the scene the RANDOM was made in
        Object* t = o.container() ? o.container()->getObject(a[0].toStr()) : nullptr;
        const int count = a[1].toInt();
        const int lo = a[2].toInt(), n = a[3].toInt();
        const bool unique = a[4].toBool();
        auto v = randomVector(lo, n, count, unique);
        auto* arr = dynamic_cast<objects::Array*>(t);
        if (count > 0 && !arr) {
            if (objects::strictMode()) objects::strictCrash("CMC_Rand_Runner::run 0x10037ded (getPlenty: the target's vt 0x40)");
            return true;
        }
        for (int i = 0; i < count; i++) {
            if (i >= (int)v.size()) {
                // random_vector's static buffer has 10000 slots; the loop reads on past them
                if (objects::strictMode()) objects::strictCrash("CMC_Rand_Runner::run 0x10037dd3 (past the 10000 slots)");
                break;
            }
            arr->add(Value::ofInt(v[(size_t)i]));
        }
        return true;
    }
    script::runnerRunRisp(o, ctx, m, a);
    return true;
}

}
