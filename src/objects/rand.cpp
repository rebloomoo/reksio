#include "objects/rand.h"

#include "engine/game.h"
#include "engine/random.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "script/interp.h"

namespace bloomoo::objects {

// CMC_Rand_Runner::run 0x10004ed5: GET case 1, GETPLENTY case 2, the rest CMC_Runner
Value RandomObj::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    // risp's runner by name (GameProfile::runnerOverrideColl, game_coll_risp.cpp); null or false for the others
    if (auto own = engine::game().runnerOverrideColl)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    // get 0x10003ac1: CXRandom::random(n) for one argument, random(min, n) for more, 0 for none
    if (m == "GET") {
        int r = 0;
        if (a.size() == 1) r = engine::random(a[0].toInt());
        else if (a.size() >= 2) {
            // getParameterInteger 0, then 1 (rikn 0x1007d53e / 0x1007d54c, riwc 0x10097cbb / 0x10097cc7, ric
            // 0x1008fe7b / 0x1008fe87)
            const int lo = a[0].toInt();
            const int n = a[1].toInt();
            r = engine::random(lo, n);
        }
        return Value::ofInt(r);
    }
    // getPlenty 0x100060a5: (array, count, min, n, unique): random_vector(min, n, count, unique),
    // then a temp INTEGER per value through the target's vcall +0xa4 (CMC_Array::add)
    if (m == "GETPLENTY") {
        if (a.size() < 5) {
            // the five parameters are read without a count check
            if (strictMode()) strictCrash("CMC_Rand_Runner::getPlenty 0x1007d5b0");
            return {};
        }
        Object* o = ctx.cont ? ctx.cont->getObject(a[0].toStr()) : nullptr;
        // getParameterString 0, getParameterInteger 1, 2, 3, getParameterBool 4, in order (rikn 0x1007d5e5..
        // 0x1007d660, riwc 0x10097d37.., ric 0x1008fef7..)
        int count = a[1].toInt();
        const int lo = a[2].toInt(), n = a[3].toInt();
        const bool unique = a[4].toBool();
        auto v = engine::randomVector(lo, n, count, unique);
        if (!o) {
            // a call through null
            if (strictMode() && count > 0) strictCrash("CMC_Rand_Runner::getPlenty 0x1007d5b0");
            return {};
        }
        if (o->type() != TArray) {
            // another type gets its own vt 0xa4 with the temp INTEGER (targetA4). the loop reads the
            // target from [esp+0x3c] each round (0x1007d6f0), so after a call that takes no
            // argument the stack is 4 bytes off: the next round's target and the return are wrong,
            // the dll's crash. the guard does that first call and stops
            if (count <= 0 || v.empty()) return {};
            A4 r = targetA4(o, Value::ofInt(v[0]));
            if (r == A4::Crash && strictMode()) strictCrash("CMC_Rand_Runner::getPlenty 0x1007d5b0 (the target's vt 0xa4)");
            if (r == A4::Unbalanced && strictMode())
                strictCrash("CMC_Rand_Runner::getPlenty 0x1007d5b0 (the stack off after vt 0xa4)");
            return {};
        }
        auto* arr = static_cast<Array*>(o);
        // N 0x1007d5b0 / W 0x1007da40: for i < count (getValue of the count's INTEGER each step) a
        // new CMC_Integer("temp") of buffer[i], vt 0xa4, deleted. over 10000 random_vector gave the
        // old buffer back and the loop reads on past its 10000 slots (0x10467d20 + 4 i): what lies
        // there is not the port's to give, so the guard stops at the buffer's end and strict stops
        for (int i = 0; i < count; i++) {
            if (i >= (int)v.size()) {
                if (strictMode()) strictCrash("CMC_Rand_Runner::getPlenty 0x1007d5b0 (past the 10000 slots)");
                break;
            }
            arr->add(Value::ofInt(v[i]));
        }
        return {};
    }
    return Object::call(ctx, m, a);
}

}
