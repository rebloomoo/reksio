#include "objects/path.h"

#include "objects/archive.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "script/cnv.h"
#include "script/interp.h"

#include <optional>

namespace bloomoo::objects {

Path::Path(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TPath) {
    if (!e) return;
    if (!e->has("NODES")) {
        // getPropertyListValue gives null and its +0x1c is read
        if (strictMode()) strictCrash("CMC_Path::CMC_Path 0x1007bd00 (no NODES: the null list is read)");
    } else {
        for (const std::string& n : e->getList("NODES")) nodes.emplace_back(c ? c->getObject(n) : nullptr);
    }
    initHandlers(c, e);
}

Object* Path::node(int i, const char* fn) const {
    if (i < 0 || i >= (int)nodes.size()) {
        if (strictMode()) strictCrash(fn);
        return nullptr;
    }
    const ObjRef& r = nodes[(size_t)i];
    if (r.p && !r.live()) {
        // the array keeps the pointer of an object deleted since
        if (strictMode()) strictCrash(fn);
        return nullptr;
    }
    return r.p;
}

CxBuf Path::toStringBuf() const {
    CxBuf acc = cxOfText("");
    for (int i = 0; i < (int)nodes.size(); i++) {
        cxAppendCStr(acc, "[");
        Object* o = node(i, "CMC_Path::toString 0x1007bef0 (a node deleted since)");
        if (!o) {
            // a null node's vt 0x1c is read through null
            if (strictMode()) strictCrash("CMC_Path::toString 0x1007bef0 (a null node)");
        } else {
            cxAppend(acc, o->toStringBuf());
        }
        cxAppendCStr(acc, "]");
    }
    return acc;
}

void Path::archive(XArchive& ar) {
    serializeBase(ar);
    if (ar.storing) {
        ar.putInt((int32_t)nodes.size());
        for (int i = 0; i < (int)nodes.size(); i++) {
            Object* o = node(i, "CMC_Path::serialize 0x1007c000 (a node deleted since)");
            if (!o) {
                if (strictMode()) strictCrash("CMC_Path::serialize 0x1007c000 (getName of a null node)");
                ar.putString("");
                continue;
            }
            ar.putString(o->name());
        }
        return;
    }
    if (ar.data.size() - std::min(ar.pos, ar.data.size()) < 4 && strictMode())
        strictCrash("CMC_Path::serialize 0x1007c000 (a short count read over the archive pointer)");
    int32_t n = 0;
    ar.getInt(n);
    nodes.clear();
    for (int i = 0; i < n; i++) {
        std::string name;
        ar.getString(name);
        nodes.emplace_back(container_ ? container_->getObject(name) : nullptr);
    }
}

// CMC_Path_Runner::run N 0x1007c520 / W 0x1007c9b0: ADD 1, GETNODE 2, GETSIZE 3, SETPROPERTY 4,
// GETPROPERTY 5 (names N 0x1007c600 / W 0x1007ca90), the rest CMC_Runner::run
Value Path::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    // getParameterString / Integer / Double (runner vt 0x40 / 0x3c / 0x38) of a missing argument
    // read past the vector; a non-variable one is converted past its vtable
    // one getParameter of argument i (the typed getter's convert is the caller's)
    auto param = [&](size_t i, const char* fn) -> std::optional<Value> {
        if (i >= a.size()) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        Value v = a[i];
        if (v.obj) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        return v;
    };
    if (m == "ADD") {
        // N 0x1007c200: getObject(getParameterString 0) in the calling container, added (a missing
        // one as null); returns null
        const std::optional<Value> p = param(0, "CMC_Path_Runner::add 0x1007c200 (getParameterString 0)");
        Container* c = ctx.cont ? ctx.cont : container_;
        nodes.emplace_back(p && c ? c->getObject(p->toStr()) : nullptr);
        return {};
    }
    if (m == "GETNODE") {
        // N 0x1007c2c0: a pooled string of getName of the node at getParameterInteger 0, no
        // bounds test (a null node's name is read through null)
        const std::optional<Value> p = param(0, "CMC_Path_Runner::getNode 0x1007c2c0 (getParameterInteger 0)");
        Object* o = node(p ? p->toInt() : 0, "CMC_Path_Runner::getNode 0x1007c2c0 (an index outside the nodes)");
        if (!o) {
            if (strictMode()) strictCrash("CMC_Path_Runner::getNode 0x1007c2c0 (getName of a null node)");
            return Value::ofStr("");
        }
        return Value::ofStr(o->name());
    }
    // case 3: a pooled integer of +0x48's count
    if (m == "GETSIZE") return Value::ofInt((int)nodes.size());
    if (m == "SETPROPERTY") {
        // N 0x1007c350: getParameterString 0 == "DENSITY": +0x50 = getParameterDouble 1; any other
        // key nothing; returns null
        const std::optional<Value> k = param(0, "CMC_Path_Runner::setProperty 0x1007c350 (getParameterString 0)");
        if (k && k->toStr() == "DENSITY") {
            const std::optional<Value> v = param(1, "CMC_Path_Runner::setProperty 0x1007c350 (getParameterDouble 1)");
            density = v ? v->toDbl() : 0.0;
        }
        return {};
    }
    if (m == "GETPROPERTY") {
        // N 0x1007c420: "DENSITY": a pooled double of +0x50, else null
        const std::optional<Value> k = param(0, "CMC_Path_Runner::getProperty 0x1007c420 (getParameterString 0)");
        if (k && k->toStr() == "DENSITY") return Value::ofDbl(density);
        return {};
    }
    return Object::call(ctx, m, a);
}

}
