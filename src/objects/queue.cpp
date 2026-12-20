#include "objects/queue.h"

#include "engine/game.h"

#include "script/cnv.h"
#include "script/interp.h"

namespace bloomoo::objects {

Queue::Queue(Container* c, const script::CnvElement* e, bool lifo)
    : Object(c, e ? e->name : "temp", lifo ? TLifo : TFifo), lifoPop(lifo && e) {
    if (e) initHandlers(c, e);
}

Value Queue::pop() {
    if (items.empty()) return {};
    Value v;
    if (lifoPop) {
        v = items.back();
        items.pop_back();
    } else {
        v = items.front();
        items.pop_front();
    }
    return v;
}

// CMC_Quene_Runner::run N 0x1007d0e0 / W 0x1007d570: PUSH 1, POP 2, GETSIZE 3, ISEMPTY 4, the rest
// CMC_Runner::run. the queue is the object's vt 0xa0 (N 0x1007ca00, +0x48)
Value Queue::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "PUSH") {
        // N 0x1007cfc0: per argument getParameter (vt 0x30, an expression calculated), copyVariable
        // N 0x1009f280 (a pooled copy of an INTEGER, STRING, BOOL or DOUBLE, null for any other
        // type), the queue's vt 0x5c push; returns null
        for (size_t i = 0; i < a.size(); i++) {
            const Value v = a[i].get();
            if (v.obj) {
                push(Value{});
                continue;
            }
            Value c = v;
            c.var = nullptr;
            push(c);
        }
        return {};
    }
    if (m == "POP") {
        // N 0x1007cf30: an empty queue: onSignal("ONEMPTY") (vt 0x94) and a pooled "NULL" string;
        // else the queue's vt 0x60 pop, the pooled copy itself (null for a null one pushed)
        if (items.empty()) {
            onSignal("ONEMPTY");
            // ric's pop 0x1008f810: no "NULL", the queue's pop after the signal (what a handler pushed, else null)
            if (engine::game().queuePopAfterEmpty) return pop();
            return Value::ofStr("NULL");
        }
        return pop();
    }
    // case 3: a pooled integer of the count (+0x1c)
    if (m == "GETSIZE") return Value::ofInt((int)items.size());
    // N 0x1007d070: a pooled bool of count == 0
    if (m == "ISEMPTY") return Value::ofBool(items.empty());
    return Object::call(ctx, m, a);
}

}
