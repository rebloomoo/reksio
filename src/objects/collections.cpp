#include "objects/collections.h"
#include "platform/board.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/findfile.h"
#include "engine/paths.h"
#include "engine/random.h"
#include "objects/animo.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/structure.h"
#include "objects/variable.h"
#include "engine/game.h"
#include "objects/x87_math.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace bloomoo::objects {

using script::VType;

// the dll reads arguments past the parameter vector (CMC_Runner::getParameter 0x1000605f);
// strict mode stops there, the default carries on with a safe value
static bool missing(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

// a hang in the dll: strict mode spins like it, the default returns
static void dllHang() {
    volatile bool spin = true;
    while (spin) {
    }
}

// an element as CMC_Array::add stores it: the variable's own copy (clone, vcall +0x18)
Value arrayElem(const Value& v) {
    if (v.type == VType::None) return Value::ofStr(v.toStr());
    Value r = v;
    r.obj = nullptr;
    r.var = nullptr;
    r.flow = script::Flow::None;
    return r;
}
static Value elem(const Value& v) { return arrayElem(v); }

// the zero of an element's type as shiftLeft 0x10001915 makes it ("NULL" for a string)
static Value zeroOf(VType t) {
    switch (t) {
    case VType::Int: return Value::ofInt(0);
    case VType::Str: return Value::ofStr("NULL");
    case VType::Bool: return Value::ofBool(false);
    case VType::Dbl: return Value::ofDbl(0.0);
    default: return {};
    }
}

// CMC_Double::getValue on any element: an int clone keeps 0 as its default (+0x54), so its 8
// bytes are the value then 0; bool and string elements read garbage (converted here)
static double rawDouble(const Value& v) {
    if (v.type == VType::Dbl) return v.d;
    if (v.type == VType::Int) {
        uint64_t u = (uint32_t)v.i;
        double d;
        std::memcpy(&d, &u, 8);
        return d;
    }
    return v.toDbl();
}

// ---- archive elements (CMC_*::store / CMC_VariableFactory::restore 0x1000236a) -------

static void put32(std::string& d, uint32_t v) {
    for (int i = 0; i < 4; i++) d += (char)((v >> (8 * i)) & 0xff);
}

// the file as CXArchive reads it, fread(p, 1, n, file): past the end only what is left arrives,
// in the low bytes, and the rest of the destination keeps what it held (a little endian host)
struct ArIn {
    const std::string& d;
    size_t o = 0;
    void read(void* p, size_t n) {
        size_t k = std::min(n, d.size() - o);
        std::memcpy(p, d.data() + o, k);
        o += k;
    }
    // operator>>(int*) 0x100f0380: 4 bytes straight into the destination
    void i32(int32_t& v) { read(&v, 4); }
};

// CMC_VariableFactory::restore 0x1009f140: >> type, then allocInteger / String / Bool / Double for
// 1..4 and their restore (vt 0xe4); any other type calls vt 0xe4 on null. the type local is not
// set before the read and the pool slots keep their last value: both are 0 here
static bool restoreTyped(ArIn& in, int32_t t, Value& out, const char* fn, uint32_t* boolDword = nullptr);

static bool readElem(ArIn& in, Value& out, const char* fn) {
    int32_t t = 0;
    in.i32(t);
    return restoreTyped(in, t, out, fn);
}

// the variables' restore (vt 0xe4) by type: the value only, no type id
static bool restoreTyped(ArIn& in, int32_t t, Value& out, const char* fn, uint32_t* boolDword) {
    switch (t) {
    case 1: {
        // CMC_Integer::restore 0x10068850: >> int into +0x50
        int32_t v = 0;
        in.i32(v);
        out = Value::ofInt(v);
        return true;
    }
    case 2: {
        // CMC_String::restore 0x1008ffe0 -> >> CXString 0x100f0510: the length's slot holds the
        // archive pointer before the read (0 here); <= 0 is "", else new[len + 1], fread, a NUL at
        // the end, operator= (the text up to the first NUL; what fread left is garbage, 0 here)
        int32_t len = 0;
        in.i32(len);
        if (len <= 0) {
            out = Value::ofStr("");
            return true;
        }
        std::string b(std::min((size_t)len, in.d.size() - in.o), '\0');
        in.read(b.data(), b.size());
        out = Value::ofStr(b.substr(0, b.find('\0')));
        return true;
    }
    case 3: {
        // CMC_Bool::restore 0x100461e0: >> int over the bool byte +0x50 and the 3 after it, so
        // the value is the dword's low byte; the bytes above it land on the default byte +0x51 and +0x52, +0x53
        // (Variable::restoreBoolDword)
        uint8_t b[4] = {};
        in.read(b, 4);
        if (boolDword) *boolDword = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
        Value v;
        v.type = VType::Bool;
        v.b = b[0];
        out = v;
        return true;
    }
    case 4: {
        // CMC_Double::restore 0x10053420 -> CXArchive >> double 0x100f03b0: an i32 (its slot holds
        // the archive pointer before the read, 0 here), fild, fdiv by 10000.0 (0x1019dcb0), fstp
        // riu's restore 0x10048fe0 -> >> __int64 0x1000ecb0: fread of the double's 8 bytes over +0x40 (0 before)
        if (engine::game().archiveDoubleRaw) {
            uint8_t b[8] = {};
            in.read(b, 8);
            double d;
            std::memcpy(&d, b, 8);
            out = Value::ofDbl(d);
            return true;
        }
        int32_t v = 0;
        in.i32(v);
        // (riwc's own conversion: archiveDoubleIn)
        out = Value::ofDbl(archiveDoubleIn(v));
        return true;
    }
    default:
        if (strictMode()) strictCrash(fn);
        return false;
    }
}

void restoreValue(const std::string& d, size_t& off, VType t, Value& out, uint32_t* boolDword) {
    ArIn in{d, off};
    restoreTyped(in, (int32_t)t, out, "CMC_Variable::restore (vt 0xe4) of an unknown type", boolDword);
    off = in.o;
}

static void writeElem(std::string& d, const Value& v) {
    switch (v.type) {
    case VType::Int: put32(d, 1), put32(d, (uint32_t)v.i); break;
    // CMC_Bool::store 0x100461b0: the byte widened to a dword
    case VType::Bool: put32(d, 3), put32(d, (uint32_t)v.b); break;
    // CMC_Double::store 0x100533e0 -> CXArchive << double 0x100f0600: fmul by 10000.0, _ftol2
    // 0x1015b1c0 (its sse2 path, cvttsd2si), 4 bytes: fixed point, 4 decimals kept
    // (riwc's own conversion: archiveDoubleOut)
    case VType::Dbl:
        put32(d, 4);
        // riu's store 0x10048fb0 -> << __int64 0x1000ee30: the double's 8 bytes
        if (engine::game().archiveDoubleRaw) {
            uint64_t u;
            std::memcpy(&u, &v.d, 8);
            put32(d, (uint32_t)u), put32(d, (uint32_t)(u >> 32));
        } else {
            put32(d, (uint32_t)archiveDoubleOut(v.d));
        }
        break;
    // CMC_String::store N 0x1008ffa0 / W 0x10090430: << type, then << CXString 0x100f0290 of a
    // CXString(const&) copy (malloc of the capacity, strcpy): u32 +4, fwrite(buffer, +4). past a
    // padded text the copy has its NUL and then the new block's own bytes: strict stops, 0 here
    default: {
        std::string s = v.toStr();
        const int pad = v.type == VType::Str ? v.padLen : 0;
        put32(d, 2), put32(d, (uint32_t)(s.size() + (size_t)pad));
        d += s;
        if (pad > 0) {
            d += '\0';
            if (pad > 1 && strictMode()) strictCrash("CMC_String::store 0x1008ffa0 (heap bytes after a padded text)");
            d.append((size_t)pad - 1, '\0');
        }
    }
    }
}

void storeValue(std::string& d, const Value& v) { writeElem(d, v); }

// ---- ARRAY ------------------------------------------------------------------

// CMC_Array::CMC_Array 0x1000431d: marker -1, SENDONCHANGE
Array::Array(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TArray) {
    if (!e) return;
    // riu's ctor 0x100370f0 reads no SENDONCHANGE: nothing in its CMC_Array calls onChanged
    if (!engine::game().arrayNoOnChanged) sendOnChange = e->getBool("SENDONCHANGE");
    initHandlers(c, e);
}

// CMC_Array::clone 0x1000772f: an array "cloned" with copies of the elements; the two
// argument ctor leaves SENDONCHANGE off and the marker at -1
std::unique_ptr<Object> Array::cloneObject() {
    auto a = std::make_unique<Array>(container_, nullptr);
    a->items = items;
    return a;
}

std::string Array::resolve(const std::string& file) const {
    return engine::resolveFile(file, container_ ? container_->fileDir() : "");
}

// find 0x100010d2 / contains 0x10002671: the element's equals (its own type decides)
bool Array::compareArr(Object* other) const {
    if (!other) {
        // other->vt 0xd8 on null (lst 0x1003a8a9)
        if (strictMode()) strictCrash("CMC_Array::compareArr 0x1003a8a0 (vt 0xd8 of a missing object)");
        return false;
    }
    auto* o = dynamic_cast<Array*>(other);
    if (!o) {
        // vt 0xd8 of an object that is no ARRAY is its own slot there
        if (strictMode()) strictCrash("CMC_Array::compareArr 0x1003a8a0 (vt 0xd8 of an object that is no ARRAY)");
        return false;
    }
    if (o->items.size() != items.size()) return false;
    // this->get(i) (vt 0xa0), its vt 0xb4 equals with the other's get(i): a hit is false
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].equals(o->items[i])) return false;
    return true;
}

int Array::find(const Value& v) const {
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].equals(v)) return (int)i;
    return -1;
}

int Array::reverseFind(const Value& v) const {
    for (int i = (int)items.size() - 1; i >= 0; i--)
        if (items[i].equals(v)) return i;
    return -1;
}

std::string Array::toString() const {
    std::string s;
    for (size_t i = 0; i < items.size(); i++) {
        if (i) s += ',';
        s += items[i].toStr();
    }
    return s;
}

void Array::add(const Value& v) {
    listAdd(elem(v));
    // the index passed is size - 2, so the first ADD reports -1
    onChanged((int)items.size() - 2);
}

std::vector<std::string> Array::signalNames() const {
    if (engine::game().arrayNoOnChanged) return {"ONINIT", "ONDONE", "ONSIGNAL"};
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCHANGED"};
}

// the CMC_Object+0x34 flag [3] is set by any behaviour whose name starts with ONCHANGED
void Array::onChanged(int index) {
    if (!sendOnChange) return;
    if (!signalFlag("ONCHANGED")) return;
    if (!onSignal("ONCHANGED^" + std::to_string(index))) onSignal("ONCHANGED");
}

// load 0x10007270: removeAll first (also when the file does not open), >> count (its slot holds
// the cookie before the read, 0 here), then count times restore and add(); a short file is read
// on (fread semantics), and a type left unread ends it at the unknown type
bool Array::load(const std::string& file) {
    removeAllElems();
    auto data = platform::vfs().read(resolve(file));
    if (!data) return false;
    ArIn in{*data};
    int32_t n = 0;
    in.i32(n);
    for (int32_t i = 0; i < n; i++) {
        Value v;
        if (!readElem(in, v, "CMC_VariableFactory::restore 0x1009f140 (unknown type)")) break;
        add(v);
    }
    return true;
}

// serialize 0x1003aa90: CMC_Object::serialize 0x100016bd (the name and the behaviour table, not
// part of the rewrite and not written, as for CMC_EditBox), then only the SENDONCHANGE byte
// +0x50: << bool storing, >> bool loading. no elements, no marker
void Array::serialize(XArchive& ar) {
    uint8_t b = sendOnChange ? 1 : 0;
    if (ar.storing) return ar.putBool(b);
    ar.getBool(b);
    sendOnChange = b != 0;
}

void Array::save(const std::string& file) const {
    std::string d;
    put32(d, (uint32_t)items.size());
    for (auto& v : items) writeElem(d, v);
    platform::vfs().write(resolve(file), d);
}

// what the target's vt 0xa4 does when FINDALL 0x1003bf40 and COPYTO 0x1003daa0 call it with one
// pointer (a new CMC_Integer "temp" per index found, deleted right after, or the element
// itself), by the target's vtable (read from both dlls' export tables):
// - ARRAY add 0x100023b0: a clone appended. returns as it was called
// - INTEGER / STRING / BOOL / DOUBLE clear 0x10007216 / 0x10006f14 / 0x10001fb4 / 0x10003963,
//   STRUCT clear 0x10006f91 (every field's clear), ANIMO removeCollisionsMonitoring 0x10005f51,
//   KEYBOARD getLatestKeys 0x100078ab (returns +0x60): no argument, so the pushed pointer stays
//   and the caller's stack is 4 bytes off after it
// - every other type: the call crashes or leaves a pointer the dll uses later. a 0 in the slot
//   (BUTTON, SOUND, TEXT, TIMER, FONT, SEQUENCE, PATTERN, SCROLL, SYSTEM, DIALOG, DATABASE, the
//   conditions, CANVAS_OBSERVER, VIRTUALGRAPHICSOBJECT, INTERNET, EDITBOX, STATICFILTER, and
//   RANDOM, a plain CMC_Object), more arguments than one (MULTIARRAY set(int*, var), IMAGE load,
//   CANVAS create, GRBUFFER draw, MOUSE setClipRect, CNVLOADER release, NETCLIENT / NETSERVER
//   sendVar), the pure call of NETPEER, or the pointer kept (BEHAVIOUR addTempObject 0x10001f41,
//   CLASS addObject 0x1000376a, a scene's addObject 0x100054c5, GROUP next(int) 0x100021ee with
//   the pointer as the step, JOYSTICK setIfc 0x100050bf as its input device)
A4 targetA4(Object* t, const Value& arg) {
    switch (t->type()) {
    case TArray:
        static_cast<Array*>(t)->add(arg);
        return A4::Clean;
    case TInteger:
    case TString:
    case TBool:
    case TDouble:
        if (auto* v = dynamic_cast<Variable*>(t)) v->clear();
        return A4::Unbalanced;
    case TStructure:
        if (auto* s = dynamic_cast<Structure*>(t))
            for (auto& f : s->fields)
                if (f.var) f.var->clear();
        return A4::Unbalanced;
    case TAnimo:
        if (auto* an = dynamic_cast<Animo*>(t)) an->removeCollisionsMonitoring();
        return A4::Unbalanced;
    case TKeyboard: return A4::Unbalanced;
    default: return A4::Crash;
    }
}

// a parameter by its place, 0 past the vector
static int argInt(const script::Args& a, size_t i) { return i < a.size() ? a[i].toInt() : 0; }
static double argDbl(const script::Args& a, size_t i) { return i < a.size() ? a[i].toDbl() : 0.0; }

// CMC_Array_Runner::run 0x10007568, method table prepareMthHashSet 0x100021fd
Value Array::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    Container* c = ctx.cont ? ctx.cont : container_;
    int size = (int)items.size();
    blockSync();
    if (auto own = engine::game().runnerOverrideColl) {
        if (Value r; own(*this, ctx, m, a, r)) return r;
    } else if (auto over = engine::game().runnerOverride) {
        if (Value r; over(*this, ctx, m, a, r)) return r;
    }

    // add 0x10004bce: every argument, in order
    if (m == "ADD") {
        for (size_t i = 0; i < a.size(); i++) add(a[i].get());
        return {};
    }
    if (m == "GETSIZE") return Value::ofInt(size);
    // insertAt 0x10003c06 -> 0x10001e56: only 0 <= i < size, a copy, onChanged(i). CXArray::insertAt 0x1002c9c0
    // shifts the whole block up by one (collections_block.cpp), the slots past the count too
    if (m == "INSERTAT") {
        if (missing(a, 2, "CMC_Array_Runner::insertAt 0x1003bc20")) return {};
        int i = argInt(a, 0);
        if (valid(i)) {
            listInsertAt(i, elem(a[1]));
            onChanged(i);
        }
        return {};
    }
    // removeAt 0x100035c1: integer index, ignored outside 0..size-1, no signal. CMC_Array::removeAt 0x10039be0:
    // get(i), CXArray::removeAt 0x1002caa0 (the old last pointer stays in slot [size]), the element deleted
    if (m == "REMOVEAT") {
        if (missing(a, 1, "CMC_Array_Runner::removeAt 0x1003bcc0")) return {};
        int i = argInt(a, 0);
        if (valid(i)) removeAtElem(i, false);
        return {};
    }
    // changeAt 0x10004bf1 -> 0x100060aa: the element is replaced by a copy of the new value
    // (its type too), onChanged(i)
    if (m == "CHANGEAT") {
        if (missing(a, 2, "CMC_Array_Runner::changeAt 0x1003bd40")) return {};
        int i = argInt(a, 0);
        if (valid(i)) {
            changeAtElem(i, elem(a[1]), false);
            onChanged(i);
        }
        return {};
    }
    // run case 6: vcall removeAll 0x100010b4 (0x10039c30: every element deleted, CXArray::removeAll 0x1002caf0 the
    // count 0), no signal
    if (m == "REMOVEALL") return removeAllElems(), Value{};
    // get 0x10006668: a copy, "NULL" outside the array
    if (m == "GET") {
        if (missing(a, 1, "CMC_Array_Runner::get 0x1003be00")) return Value::ofStr("NULL");
        int i = argInt(a, 0);
        return valid(i) ? items[i] : Value::ofStr("NULL");
    }
    // remove 0x100033f5 -> 0x10002b3f: the first equal element, no signal
    if (m == "REMOVE") {
        if (missing(a, 1, "CMC_Array_Runner::remove 0x1003bec0")) return {};
        int i = find(a[0]);
        if (i >= 0) removeAtElem(i, false);
        return {};
    }
    if (m == "FIND") {
        if (missing(a, 1, "CMC_Array_Runner::find 0x1003bef0")) return Value::ofInt(-1);
        return Value::ofInt(find(a[0]));
    }
    // reversefind 0x10006e2e -> 0x10006000: the last equal element
    if (m == "REVERSEFIND") {
        if (missing(a, 1, "CMC_Array_Runner::reversefind 0x1003c3a0")) return Value::ofInt(-1);
        return Value::ofInt(reverseFind(a[0]));
    }
    // findAll 0x100041dd: (target, v1, v2, ...): every index equal to each value is add()ed to
    // the target as an INTEGER; returns how many were found
    if (m == "FINDALL") {
        if (missing(a, 1, "CMC_Array_Runner::findAll 0x1003bf40")) return Value::ofInt(0);
        Object* t = c ? c->getObject(a[0].toStr()) : nullptr;
        int total = 0;
        bool gone = false;  // the dll would have crashed: the default calls nothing more
        for (size_t k = 1; k < a.size(); k++) {
            // getParameter k once per value (0x1003bff1)
            const Value want = a[k];
            std::vector<int> hits;
            for (int i = 0; i < (int)items.size(); i++)
                if (items[i].equals(want)) hits.push_back(i);
            total += (int)hits.size();
            if (hits.empty() || gone) continue;
            // a missing target is a call through null
            if (!t) {
                if (strictMode()) strictCrash("CMC_Array_Runner::findAll 0x1003bf40");
                continue;
            }
            // the loop keeps the target at [esp + 0x18]: after a callee that left the stack 4
            // bytes off, the next index or the code after the loop reads the wrong slot
            for (int i : hits) {
                A4 r = targetA4(t, Value::ofInt(i));
                if (r == A4::Clean) continue;
                if (strictMode())
                    strictCrash(r == A4::Unbalanced ? "CMC_Array_Runner::findAll 0x1003bf40 (the stack 4 bytes off)"
                                                    : "CMC_Array_Runner::findAll 0x1003bf40 (the target's vt 0xa4)");
                gone = true;
                break;
            }
        }
        return Value::ofInt(total);
    }
    if (m == "CONTAINS") {
        if (missing(a, 1, "CMC_Array_Runner::contains 0x1003c3f0")) return Value::ofBool(false);
        return Value::ofBool(find(a[0]) >= 0);
    }
    // saveINI 0x10006b45: PutString(container, name, toString())
    if (m == "SAVEINI") {
        iniPut(container_ ? container_->name() : "", name_, toString());
        return {};
    }
    // loadINI 0x10002dec: GetString, removeAll, each ',' piece a STRING element (straight into
    // the vector: no copy, no signal)
    if (m == "LOADINI") {
        std::string s = iniGet(container_ ? container_->name() : "", name_);
        removeAllElems();
        for (auto& p : script::tokenize(s, ",")) listAdd(Value::ofStr(p));
        return {};
    }
    // next 0x1000263a -> 0x1000719e / prev 0x1000684d -> 0x10001f96: the marker moves by the
    // argument (1 without one) and wraps; a copy of the element there.
    // CMC_Array::next 0x1003a2e0: marker += n, while (size <= marker) marker -= size.
    // CMC_Array::prev 0x1003a2a0: marker -= n, while (marker < 0) marker += size.
    // on an empty array the loop never ends when it runs (next: the marker at or above 0, prev:
    // below 0); otherwise the element is read unchecked, so a marker outside the vector (an
    // empty one, or a step against the direction) reads foreign memory and the runner calls
    // vt 0x18 on it. strict mode hangs or stops there, the default keeps the marker, returns null
    if (m == "NEXT" || m == "PREV") {
        int n = a.empty() ? 1 : argInt(a, 0);
        if (m == "NEXT") {
            marker = (int)((uint32_t)marker + (uint32_t)n);
            if (size <= marker) {
                if (size == 0) {
                    if (strictMode()) dllHang();
                    return {};
                }
                marker %= size;
            }
        } else {
            marker = (int)((uint32_t)marker - (uint32_t)n);
            if (marker < 0) {
                if (size == 0) {
                    if (strictMode()) dllHang();
                    return {};
                }
                marker %= size;
                if (marker < 0) marker += size;
            }
        }
        // the slot read as it is: at or past the size after a removal it is the old last element (CXArray::removeAt
        // 0x1002caa0 leaves it, PREV(0) or a step against the direction gets there), the runner's clone (vt 0x18) of
        // it a copy. riwc 0x100485b0 / 0x100485e0, ric 0x1006fd50 / 0x10042610, riu 0x10051160 (PREF) the same
        SlotRead r = slotAt(marker);
        if (r.kind != SlotKind::Elem) {
            if (strictMode()) strictCrash(m == "NEXT" ? "CMC_Array::next 0x1003a2e0 (a slot with no element)"
                                                      : "CMC_Array::prev 0x1003a2a0 (a slot with no element)");
            return {};
        }
        return *r.v;
    }
    // addClones 0x10002419 -> 0x100015dc: (name[, from = 1][, to = clone count]) of an existing
    // object; STRING elements NAME_from .. NAME_to, each with onChanged(size - 2)
    if (m == "ADDCLONES") {
        if (missing(a, 1, "CMC_Array_Runner::addClones 0x1003ba60")) return {};
        // getParameterString 0 once (the name kept), the clone count (vt 0x3c) before getParameterInteger 1 and 2
        // (rikn 0x1003ba95 / 0x1003baf5 / 0x1003bb09 / 0x1003bb33, riwc 0x1004aeb7.., ric 0x100453a7.., riu
        // 0x10038e90..)
        const std::string name = a[0].toStr();
        Object* o = c ? c->getObject(name) : nullptr;
        if (!o) return {};
        const int clones = o->cloneCount;
        int from = a.size() > 1 ? argInt(a, 1) : 1;
        int to = a.size() > 2 ? argInt(a, 2) : clones;
        for (int i = from; i <= to; i++) add(Value::ofStr(name + "_" + std::to_string(i)));
        return {};
    }
    // resetMarker 0x1000427d / getMarkerPos 0x10005731 / setMarkerPos 0x10003fe9 (-1 .. size-1)
    if (m == "RESETMARKER") return marker = -1, Value{};
    if (m == "GETMARKERPOS") return Value::ofInt(marker);
    if (m == "SETMARKERPOS") {
        if (missing(a, 1, "CMC_Array_Runner::setMarkerPos 0x1003c560")) return {};
        int p = argInt(a, 0);
        if (p < -1) p = -1;
        if (size <= p) p = size - 1;
        marker = p;
        return {};
    }
    // sum 0x1000357b / sub 0x100026ad / mul 0x100034e5 / div 0x10003b25: every element
    // calculate(arg, 1..4) and set, onChanged per element
    if (m == "SUM" || m == "SUB" || m == "MUL" || m == "DIV") {
        if (missing(a, 1, "CMC_Array_Runner::sum/sub/mul/div")) return {};
        int op = m == "SUM" ? script::OpAdd : m == "SUB" ? script::OpSub : m == "MUL" ? script::OpMul : script::OpDiv;
        // getParameter 0 once, before the loop (rikn 0x1003c61a, riwc 0x1004b681, ric 0x10045bb1, riu 0x10039331)
        const Value p0 = a[0];
        for (int i = 0; i < (int)items.size(); i++) {
            SlotRead r = slotAt(i);
            if (r.kind != SlotKind::Elem) {
                if (strictMode()) strictCrash("CMC_Array::sum/sub/mul/div (a counted slot with no element)");
                continue;
            }
            *r.v = r.v->calculate(p0, op).convert(r.v->type);
            touched(r);
            onChanged(i);
        }
        return {};
    }
    // suma 0x10005894 / suba 0x10006c76 / mula 0x100071b2 / diva 0x10007086: (name[, from][, to]),
    // -1 keeps the default (from 0 for SUMA, -1 for the others; to size - 1). the named object
    // is looked up and dropped, and each element is calculated with itself: x+x, x-x, x*x, x/x
    if (m == "SUMA" || m == "SUBA" || m == "MULA" || m == "DIVA") {
        if (missing(a, 1, "CMC_Array_Runner::suma/suba/mula/diva")) return {};
        int op = m == "SUMA" ? script::OpAdd : m == "SUBA" ? script::OpSub : m == "MULA" ? script::OpMul : script::OpDiv;
        int from = m == "SUMA" ? 0 : -1, to = size - 1;
        // getParameterString 0 (the name, looked up and dropped), then getParameterInteger 1 and 2, each once
        // (rikn 0x1003c676 / 0x1003c6e0 / 0x1003c70f, riwc 0x1004b6c8.., ric 0x10045bf8.., riu 0x10039378..)
        (void)a[0].toStr();
        if (a.size() > 1)
            if (int v = argInt(a, 1); v != -1) from = v;
        if (a.size() > 2)
            if (int v = argInt(a, 2); v != -1) to = v;
        for (int i = from; i <= to; i++) {
            // the index is not checked (rikn 0x1003b030.., riwc 0x10048900.., ric 0x10042930.., riu 0x10037dd0..):
            // -1 (the default of three of them) reads before the vector; past the size after a removal the slot holds
            // the old last element (collections_block.cpp), which is calculated with itself again
            SlotRead r = slotAt(i);
            if (r.kind != SlotKind::Elem) {
                if (strictMode()) strictCrash("CMC_Array::suma/suba/mula/diva");
                continue;
            }
            *r.v = r.v->calculate(*r.v, op).convert(r.v->type);
            touched(r);
            onChanged(i);
        }
        return {};
    }
    return callLater(ctx, m, a, c, size);
}

Value Array::callLater(script::Ctx& ctx, const std::string& m, script::Args& a, Container* c, int size) {
    // _min 0x1000580d / _max 0x10005137: INTEGER elements only, from 1000000 / 0
    if (m == "MIN" || m == "MAX") {
        int r = m == "MIN" ? 1000000 : 0;
        for (auto& v : items)
            if (v.type == VType::Int && (m == "MIN" ? v.i < r : r < v.i)) r = v.i;
        return Value::ofInt(r);
    }
    // mind 0x100040f2: DOUBLE elements only, from 1000000.0
    if (m == "MIND") {
        double r = 1000000.0;
        for (auto& v : items)
            if (v.type == VType::Dbl && v.d < r) r = v.d;
        return Value::ofDbl(r);
    }
    // maxd 0x10004e94: every element read as a CMC_Double, from 0.0
    if (m == "MAXD") {
        double r = 0.0;
        for (auto& v : items) {
            double d = rawDouble(v);
            if (r < d) r = d;
        }
        return Value::ofDbl(r);
    }
    // getSumValue 0x10003a2b: the INTEGER elements only
    if (m == "GETSUMVALUE") {
        int s = 0;
        for (auto& v : items)
            if (v.type == VType::Int) s = (int)((unsigned)s + (unsigned)v.i);
        return Value::ofInt(s);
    }
    if (m == "LOAD") {
        if (missing(a, 1, "CMC_Array_Runner::load 0x1003d390")) return {};
        return load(a[0].toStr()), Value{};
    }
    if (m == "SAVE") {
        if (missing(a, 1, "CMC_Array_Runner::save 0x1003d3e0")) return {};
        return save(a[0].toStr()), Value{};
    }
    // sort 0x10001ef6 -> 0x10002176: a CSortedVector (an element goes before the first one
    // that compares greater, so equal ones keep their order), ascending for TRUE, else reversed.
    // no signal
    if (m == "SORT") {
        if (missing(a, 1, "CMC_Array_Runner::sort 0x1003d430")) return {};
        bool asc = a[0].toBool();
        // the list's removeAll and an add per pointer in the new order: the counted slots permuted, the ones past
        // the count kept (CXVector::removeAll of riu / risp clears the counted ones first, the adds fill them again)
        std::vector<size_t> sorted;
        for (size_t k = 0; k < items.size(); k++) {
            size_t pos = sorted.size();
            for (size_t i = 0; i < sorted.size(); i++)
                if (items[sorted[i]].compare(items[k]) > 0) {
                    pos = i;
                    break;
                }
            sorted.insert(sorted.begin() + (long)pos, k);
        }
        if (!asc) std::reverse(sorted.begin(), sorted.end());
        std::vector<Value> vs;
        std::vector<uint32_t> ids;
        for (size_t k : sorted) vs.push_back(items[k]), ids.push_back(blk.slots[k]);
        items = std::move(vs);
        for (size_t k = 0; k < ids.size(); k++) blk.slots[k] = ids[k];
        return {};
    }
    // case 0x37 returns null without doing anything
    if (m == "SORTMANY") return {};
    // addat 0x10005e16 / subat 0x10002bc1 / mulat 0x100013bb / divat 0x100030f3 / modat
    // 0x10001582: element i = calculate(param 1, op), onChanged(i); the index is not checked
    if (m == "ADDAT" || m == "SUBAT" || m == "MULAT" || m == "DIVAT" || m == "MODAT") {
        if (missing(a, 2, "CMC_Array_Runner::addat/subat/mulat/divat/modat")) return {};
        int op = m == "ADDAT" ? script::OpAdd : m == "SUBAT" ? script::OpSub : m == "MULAT" ? script::OpMul
                 : m == "DIVAT" ? script::OpDiv : script::OpMod;
        int i = argInt(a, 0);
        // getParameterDouble 1 is read and dropped, then getParameter 1 is what the element calculates with (rikn
        // 0x1003ce80 / 0x1003ce98 in addat, the same in the other four; riwc 0x1004bd0b / 0x1004bd20, ric
        // 0x1004623b / 0x10046250, riu 0x1003996b / 0x10039980): an expression is calculated twice, and riu's
        // getParameterDouble leaves a DOUBLE in the slot that the second read gets
        (void)a[1].toDbl();
        const Value p1 = a[1];
        // the slot read unchecked (rikn 0x1003b430.., riwc 0x100493c0.., ric 0x100433f0.., riu 0x10038050..): at the
        // size after a removal the old last element (collections_block.cpp), changed and ONCHANGED^size sent
        SlotRead r = slotAt(i);
        if (r.kind != SlotKind::Elem) {
            if (strictMode()) strictCrash("CMC_Array::addat/subat/mulat/divat/modat");
            return {};
        }
        *r.v = r.v->calculate(p1, op).convert(r.v->type);
        touched(r);
        onChanged(i);
        return {};
    }
    // clampAt 0x10006393: (i, lo, hi) on an INTEGER or DOUBLE element through its setValue, no
    // array signal; other types untouched
    if (m == "CLAMPAT") {
        if (missing(a, 1, "CMC_Array_Runner::clampAt 0x1003d480")) return {};
        int i = argInt(a, 0);
        // get(i) unchecked (rikn 0x1003d480, riwc 0x1004c1a0, ric 0x100466d0, riu 0x10039cb0): the old last element
        // at the size after a removal
        SlotRead r = slotAt(i);
        if (r.kind != SlotKind::Elem) {
            if (strictMode()) strictCrash("CMC_Array_Runner::clampAt 0x1003d480");
            return {};
        }
        Value& v = *r.v;
        if (v.type == VType::Int) {
            if (missing(a, 3, "CMC_Array_Runner::clampAt 0x1003d480")) return {};
            int lo = argInt(a, 1), hi = argInt(a, 2);
            if (v.i < lo) v.i = lo;
            else if (hi < v.i) v.i = hi;
        } else if (v.type == VType::Dbl) {
            if (missing(a, 3, "CMC_Array_Runner::clampAt 0x1003d480")) return {};
            double lo = argDbl(a, 1), hi = argDbl(a, 2);
            if (v.d < lo) v.d = lo;
            else if (hi < v.d) v.d = hi;
        }
        touched(r);
        return {};
    }
    // dir 0x10005920: (path, mask): CPath::resolveFileName(path), CFolder::list(mask) and a
    // STRING resolved path + file name add()ed per match. here the path is "$" + the logical
    // folder, so the element resolves back to the file. CFolder chdirs into the folder and
    // list 0x100f7c10 runs CFile::findFirst(mask) with attrib 0, then findNext to -1: every
    // entry, ".", ".." and the sub-folders too
    if (m == "DIR") {
        if (missing(a, 2, "CMC_Array_Runner::dir 0x1003d620")) return {};
        std::string dir = resolve(a[0].toStr());
        while (!dir.empty() && dir.back() == '/') dir.pop_back();
        std::string prefix = "$" + dir;
        for (auto& ch : prefix)
            if (ch == '/') ch = '\\';
        if (!dir.empty()) prefix += '\\';
        engine::FindData fd;
        fd.attrib = 0;
        intptr_t h = engine::findFirst(dir + "/" + a[1].toStr(), fd);
        if (h != -1) add(Value::ofStr(prefix + fd.name));
        while (engine::findNext(h, fd) != -1) add(Value::ofStr(prefix + fd.name));
        return {};
    }
    // compare N 0x1003d900 / W 0x1003dd50 (stub 0x10003a67): allocBool first, then parameter 0
    // (vt 0x40) through CMC_String::getValue, getObject of that name in the calling container,
    // and this array's vt 0x134 compareArr with it; the result is dropped. the BOOL returned is a
    // pool variable never set, so its value is whatever the pool slot last held: the variable pool
    // model is an intended exception (not ported), FALSE here
    if (m == "COMPARE") {
        if (missing(a, 1, "CMC_Array_Runner::compare 0x1003d900")) return {};
        Object* o = c ? c->getObject(a[0].toStr()) : nullptr;
        (void)compareArr(o);
        return Value::ofBool(false);
    }
    // copyTo 0x10007667: target by name in the calling container, every element is add()ed to
    // it (appended, the target is not cleared first)
    if (m == "COPYTO") {
        if (missing(a, 1, "CMC_Array_Runner::copyTo 0x1003daa0")) return {};
        Object* t = c ? c->getObject(a[0].toStr()) : nullptr;
        auto* target = dynamic_cast<Array*>(t);
        if (!t) {
            // null: a call through null
            if (strictMode() && !items.empty()) strictCrash("CMC_Array_Runner::copyTo 0x1003daa0");
            return {};
        }
        if (!target) {
            // another type: its vt 0xa4 with the element itself. the loop lives in registers, so
            // every call is made after a callee without arguments too; the frame is read again
            // only on the way out, 4 bytes off per call, and the return goes astray
            bool off = false;
            for (size_t i = 0; i < items.size(); i++) {
                Value el = items[i];
                A4 r = targetA4(t, el);
                if (r == A4::Crash) {
                    if (strictMode()) strictCrash("CMC_Array_Runner::copyTo 0x1003daa0 (the target's vt 0xa4)");
                    return {};
                }
                off = off || r == A4::Unbalanced;
            }
            if (off && strictMode()) strictCrash("CMC_Array_Runner::copyTo 0x1003daa0 (returns with the stack off)");
            return {};
        }
        if (target == this && strictMode() && !items.empty()) dllHang();  // the size is re-read each pass
        std::vector<Value> src = items;
        for (auto& v : src) target->add(v);
        return {};
    }
    return callLast(ctx, m, a, c, size);
}

// the run switch's last cases (swap on), a function of their own so each body stays under webkit's omg tier
// size (tests/web/omgsize_test.js); virtual (collections.h), so wasm-opt keeps it apart
Value Array::callLast(script::Ctx& ctx, const std::string& m, script::Args& a, Container* c, int size) {
    // swap 0x10005bdc -> 0x1000666d: elements i and j trade places, onChanged(i), onChanged(j)
    if (m == "SWAP") {
        if (missing(a, 2, "CMC_Array_Runner::swap 0x1003d330")) return {};
        int i = argInt(a, 0), j = argInt(a, 1);
        // CMC_Array::swap 0x1003aba0 (riwc 0x10047b30, ric 0x10041b90): slot i read unchecked, old = setAt(j, it),
        // setAt(i, old), onChanged(i), onChanged(j). setAt is the list's (collections_block.cpp): CXArray stores below
        // the capacity (growing for the index), ric's CXVector below the count; nothing faults here. an index past
        // the size moves an element into a slot the count does not reach and the old slot's content (null, the old
        // last element after a removal, a freed one) into the counted ones
        swapSlots(i, j);
        onChanged(i);
        onChanged(j);
        return {};
    }
    // sendOnChange 0x10002432: +0x50 = the argument, TRUE without one
    if (m == "SENDONCHANGE") {
        sendOnChange = a.empty() ? true : a[0].toBool();
        return {};
    }
    // shiftLeft 0x10001915 / shiftRight 0x1000502e / rotateLeft 0x10005cfe / rotateRight
    // 0x100054fc: a shift drops the end element's value for the zero of its type (the object
    // moves to the other end); onChanged for every index. an empty array reads element 0
    // (and rotateLeft writes index -1)
    if (m == "SHIFTLEFT" || m == "SHIFTRIGHT" || m == "ROTATELEFT" || m == "ROTATERIGHT") {
        if (items.empty()) {
            // rotateLeft N 0x1003b8f0 (riwc 0x1004a070, ric 0x100440a0): slot 0 read, setAt(-1, it) stores nothing.
            // rotateRight N 0x1003b970 (riwc 0x1004a0d0): the word before the block read (slot -1, the heap's) and
            // setAt(0, it): a CXArray stores it in slot 0 (the capacity is tested, not the count), ric's CXVector
            // nothing. neither faults; the shifts call getType on slot 0's object
            if (m == "ROTATELEFT") return {};
            if (m == "ROTATERIGHT") {
                auto vals = snapValues();
                listSetAt(0, kSlotHeap);
                rebuild(vals);
                return {};
            }
            if (strictMode()) strictCrash("CMC_Array::shiftLeft/shiftRight");
            return {};
        }
        // the pointers move through setAt inside the count: the counted slots rotate with the values
        if (m == "SHIFTLEFT" || m == "ROTATELEFT") {
            Value first = items.front();
            items.erase(items.begin());
            items.push_back(m == "SHIFTLEFT" ? zeroOf(first.type) : first);
            std::rotate(blk.slots.begin(), blk.slots.begin() + 1, blk.slots.begin() + (long)items.size());
        } else {
            Value last = items.back();
            items.pop_back();
            items.insert(items.begin(), m == "SHIFTRIGHT" ? zeroOf(last.type) : last);
            std::rotate(blk.slots.begin(), blk.slots.begin() + (long)items.size() - 1, blk.slots.begin() + (long)items.size());
        }
        if (blk.aliased && (m == "SHIFTLEFT" || m == "SHIFTRIGHT")) {
            SlotRead r = slotAt(m == "SHIFTLEFT" ? (int)items.size() - 1 : 0);
            touched(r);
        }
        for (int i = 0; i < size; i++) onChanged(i);
        return {};
    }
    // fill 0x10004b5b: removeAll, then add(value) n times
    if (m == "FILL") {
        if (missing(a, 2, "CMC_Array_Runner::fill 0x1003c180")) return {};
        removeAllElems();
        // getParameterInteger 0, then getParameter 1 once, whatever the count (rikn 0x1003c1a4 / 0x1003c1b9)
        const int count = argInt(a, 0);
        const Value v = a[1];
        for (int n = count; n > 0; n--) add(v);
        return {};
    }
    // randomFill 0x10005ad8: (count, min, n, unique): removeAll, random_vector(min, n, count,
    // unique), an INTEGER add()ed per value
    if (m == "RANDOMFILL") {
        if (missing(a, 4, "CMC_Array_Runner::randomFill 0x1003c200")) return {};
        removeAllElems();
        // getParameterInteger 0, 1, 2, getParameterBool 3, in order (rikn 0x1003c245..0x1003c273)
        int count = argInt(a, 0);
        const int lo = argInt(a, 1), n = argInt(a, 2);
        const bool unique = a[3].toBool();
        auto v = engine::randomVector(lo, n, count, unique);
        for (int i = 0; i < count && i < (int)v.size(); i++) add(Value::ofInt(v[i]));
        return {};
    }
    return Object::call(ctx, m, a);
}

// ---- MULTIARRAY ---------------------------------------------------------------

// CMC_MultiArray::CMC_MultiArray 0x10005b9b: every dimension starts at 16
// without an element it is the (container, name) ctor 0x1006fa10: 2 dimensions, total 0, no
// sizes and no table, so GET, SET and GETSIZE crash until a LOAD
MultiArray::MultiArray(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TMultiArray) {
    if (!e) {
        hasSizes = hasTable = false;
        return;
    }
    dimensions = e->getInt("DIMENSIONS");
    reset();
    initHandlers(c, e);
}

// the ctor 0x1006fac0: total 1 shifted left by 4 per dimension, every size 16, a zeroed table
void MultiArray::reset() {
    cells.clear();
    sizes.assign(dimensions > 0 ? (size_t)dimensions : 0, 16);
    uint32_t t = 1;
    for (int i = 0; i < dimensions; i++) t <<= 4;
    totalCells = (int)t;
    hasSizes = hasTable = true;
}

MultiArray::~MultiArray() { removeAll(); }

bool MultiArray::noSizes(const char* fn) const {
    if (hasSizes) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

bool MultiArray::noTable(const char* fn) const {
    if (hasTable) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

// the loop runs to the total over the table, so a null table with a total above 0 is a crash
void MultiArray::removeAll() {
    if (totalCells > 0) noTable("CMC_MultiArray::removeAll 0x1006fc20 (no table)");
    cells.clear();
}

// one dimension (or none) reads the second size / coordinate past their arrays; 1 / 0 here
int MultiArray::index(const std::vector<int>& c) const {
    // riwc getIndex 0x100861d0 (unreachable in riwc: no MULTIARRAY in its scripts; get 0x100861f0 and set
    // 0x10086220 call it): sizes[1] * coords[1] + coords[0], the second size as the stride
    const size_t si = engine::game().multiArrayStrideSecond ? 1 : 0;
    uint32_t s0 = sizes.size() <= si ? 1 : (uint32_t)sizes[si];
    uint32_t c0 = c.size() > 0 ? (uint32_t)c[0] : 0, c1 = c.size() > 1 ? (uint32_t)c[1] : 0;
    return (int)(c1 * s0 + c0);
}

// a coordinate at or past its size doubles that size until it fits; then every cell moves
// to its getCoords 0x10006df2 (two coordinates from the old first size) in the new layout
void MultiArray::validateSize(const std::vector<int>& c) {
    // the sizes are copied first: a null +0x54 is read from the first dimension on
    if (dimensions > 0 && noSizes("CMC_MultiArray::validateSize 0x100703b0 (no sizes)")) return;
    std::vector<int> ns = sizes;
    bool grow = false;
    for (size_t i = 0; i < ns.size(); i++) {
        int ci = i < c.size() ? c[i] : 0;
        if (sizes[i] <= ci) {
            // int doubling: a size of 0, or one that wraps to 0 before it passes the coordinate,
            // stays 0 <= ci for ever
            while (ns[i] <= ci) {
                if (ns[i] == 0) {
                    if (strictMode()) dllHang();
                    return;
                }
                ns[i] = (int)((uint32_t)ns[i] * 2);
            }
            grow = true;
        }
    }
    if (!grow) return;
    uint32_t prod = 1;
    for (int s : ns) prod *= (uint32_t)s;
    // new[prod] of ints: 2 GB or more never fits the dll's 32 bit process
    if (prod >= 0x20000000u) {
        if (strictMode()) strictCrash("CMC_MultiArray::validateSize 0x100703b0 (new[] fails)");
        return;
    }
    // riwc validateSize 0x10086020 (unreachable in riwc) moves each cell by getCoords 0x10086190, i % sizes[1] and
    // i / sizes[1] of the old second size, into set (vt 0x90, getIndex with the new sizes' second): the stride is
    // the second size on both sides
    const size_t si = engine::game().multiArrayStrideSecond ? 1 : 0;
    int s0 = sizes.size() <= si ? 1 : sizes[si], n0 = ns.size() <= si ? 1 : ns[si];
    std::map<long long, Value> moved;
    for (auto& [idx, v] : cells) {
        if (idx >= totalCells) continue;
        // getCoords inline: i % sizes[0], i / sizes[0] of the old first size, idiv
        if (s0 == 0) {
            if (strictMode()) strictCrash("CMC_MultiArray::validateSize 0x100703b0 (idiv by 0)");
            break;
        }
        int c0 = (int)idx % s0, c1 = (int)idx / s0;
        // vt 0xa0 set into the new table, unchecked
        int ni = (int)((uint32_t)c1 * (uint32_t)n0 + (uint32_t)c0);
        if (ni < 0 || ni >= (int)prod) {
            if (strictMode()) strictCrash("CMC_MultiArray::validateSize 0x100703b0 (cell outside the table)");
            continue;
        }
        moved[ni] = v;
    }
    sizes = ns;
    totalCells = (int)prod;
    cells = std::move(moved);
    hasTable = true;
}

// set 0x10005074: validateSize, then a copy in the cell (the old one deleted)
void MultiArray::set(const std::vector<int>& c, const Value& v) {
    validateSize(c);
    // set(table, sizes, ...) 0x1006fda0 reads sizes[0]
    if (noSizes("CMC_MultiArray::set 0x1006fda0 (no sizes)")) return;
    int i = index(c);
    if (i < 0) {
        // a negative coordinate writes before the table
        if (strictMode()) strictCrash("CMC_MultiArray::set 0x1006fda0");
        return;
    }
    if (i >= totalCells) {
        // a total that wrapped in validateSize: the write lands past the table
        if (strictMode()) strictCrash("CMC_MultiArray::set 0x1006fda0 (past the table)");
        return;
    }
    cells[i] = elem(v);
}

// get 0x100705e0 (ilt stub 0x10001523): index < total, no lower bound and no per-coordinate check, so a first
// coordinate past its size reads another cell; a negative index reads before the cells (MOV EAX, [ECX + EAX*4] at
// 0x100705f7)
const Value* MultiArray::get(const std::vector<int>& c) const {
    if (noSizes("CMC_MultiArray::get 0x100705e0 (no sizes)")) return nullptr;
    int i = index(c);
    if (i >= totalCells) return nullptr;
    if (i < 0) {
        if (strictMode()) strictCrash("CMC_MultiArray::get 0x100705e0 (a negative index read at 0x100705f7)");
        return nullptr;
    }
    auto it = cells.find(i);
    return it == cells.end() ? nullptr : &it->second;
}

// save 0x1000271b: i32 dimensions, the sizes, then (i32 index, element) per set cell and the
// loop's end, the total (0 for a total below 1), as the end mark. without tables the dll
// crashes after what it wrote
void MultiArray::save(const std::string& file) const {
    std::string d;
    auto out = [&] { platform::vfs().write(engine::resolveFile(file, container_ ? container_->fileDir() : ""), d); };
    put32(d, (uint32_t)dimensions);
    if (dimensions > 0 && noSizes("CMC_MultiArray::save 0x1006fea0 (no sizes)")) return out();
    for (int s : sizes) put32(d, (uint32_t)s);
    if (totalCells > 0 && noTable("CMC_MultiArray::save 0x1006fea0 (no table)")) return out();
    for (auto& [idx, v] : cells) {
        if (idx < 0 || idx >= totalCells) continue;
        put32(d, (uint32_t)idx);
        writeElem(d, v);
    }
    put32(d, (uint32_t)std::max(totalCells, 0));
    out();
}

// load 0x10070040: removeAll, both tables deleted, the total 1. a file that does not open
// leaves them null, so the next GET, SET, GETSIZE, COUNT, SAVE, LOAD or the destructor crashes.
// else >> dims (a short read keeps the old count), new[dims] sizes (heap garbage before the
// reads, 0 here) whose product is the total, a zeroed table, then up to total (index, element)
// pairs: an index at or past the total ends them, a negative one writes before the table. the
// cell gets the restored pool variable's clone, the pool slot is never flushed
void MultiArray::load(const std::string& file) {
    removeAll();
    hasTable = hasSizes = false;
    sizes.clear();
    totalCells = 1;
    auto data = platform::vfs().read(engine::resolveFile(file, container_ ? container_->fileDir() : ""));
    if (!data) return;
    ArIn in{*data};
    in.i32(dimensions);
    // new[] fails when the count * 4 passes 32 bits, and 2 GB never fits the 32 bit process
    if ((uint32_t)dimensions >= 0x20000000u) {
        if (strictMode()) strictCrash("CMC_MultiArray::load 0x10070040 (new[] of the sizes fails)");
        return;
    }
    sizes.assign((size_t)dimensions, 0);
    hasSizes = true;
    for (int& s : sizes) {
        in.i32(s);
        totalCells = (int)((uint32_t)s * (uint32_t)totalCells);
    }
    if ((uint32_t)totalCells >= 0x20000000u) {
        if (strictMode()) strictCrash("CMC_MultiArray::load 0x10070040 (new[] of the table fails)");
        return;
    }
    hasTable = true;
    // the index slot holds the archive pointer before the first read (0 here), then the last index
    int32_t idx = 0;
    for (int n = 0; n < totalCells;) {
        in.i32(idx);
        if (totalCells <= idx) break;
        Value v;
        if (!readElem(in, v, "CMC_VariableFactory::restore 0x1009f140 (unknown type)")) break;
        n++;
        if (idx < 0) {
            if (strictMode()) strictCrash("CMC_MultiArray::load 0x10070040 (a cell before the table)");
            continue;
        }
        // an older clone in the cell is overwritten, not deleted
        cells[idx] = v;
    }
}

// CMC_MultiArray_Runner::run 0x1000498f
Value MultiArray::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    auto coords = [&](size_t n) {
        std::vector<int> k;
        for (size_t i = 0; i < n && i < a.size(); i++) k.push_back(a[i].toInt());
        return k;
    };
    // set 0x10005b55: the indices first, the value last; read the other way round, the value (getParameter of
    // the last, rikn 0x1007066b, riwc 0x100869ae, ric 0x1007f79e) before the indices (getParameterInteger 0..)
    if (m == "SET") {
        if (missing(a, 1, "CMC_MultiArray_Runner::set 0x10070630")) return {};
        const Value v = a.back();
        set(coords(a.size() - 1), v);
        return {};
    }
    // get 0x10003c2e: a copy, "NULL" for an empty cell; safeGet 0x100013f2: INTEGER 0 instead
    if (m == "GET" || m == "SAFEGET") {
        // cell -1 is the dword before the table, the heap's. not null, and its "type" at +0x20 is none
        // of copyVariable's 0x10003f12 four, so the call hands back no object and a SET on it does
        // nothing at all, no signal either. wine: ISASIADK set to -77 kept it through GET(-1,0) in
        // clswalker. the other cells before the table read as empty there (-31, -32, -33)
        if (noSizes("CMC_MultiArray::get 0x100705e0 (no sizes)")) return m == "GET" ? Value::ofStr("NULL") : Value::ofInt(0);
        if (index(coords(a.size())) == -1) return {};
        const Value* v = get(coords(a.size()));
        if (v && m == "SAFEGET")
            if (auto own = engine::game().multiArraySafeGet) return own(*v);
        if (v) return *v;
        return m == "GET" ? Value::ofStr("NULL") : Value::ofInt(0);
    }
    // getSize 0x1000651e: the size of a dimension, no bounds check (0 outside here)
    if (m == "GETSIZE") {
        if (missing(a, 1, "CMC_MultiArray_Runner::getSize 0x10070700")) return Value::ofInt(0);
        int dim = a[0].toInt();
        if (noSizes("CMC_MultiArray::getSize 0x1006fe90 (no sizes)")) return Value::ofInt(0);
        if (dim < 0 || dim >= (int)sizes.size()) {
            if (strictMode()) strictCrash("CMC_MultiArray::getSize 0x1006fe90");
            return Value::ofInt(0);
        }
        return Value::ofInt(sizes[dim]);
    }
    // count 0x1000683e -> 0x10004309: set cells whose equals takes the value
    if (m == "COUNT") {
        if (missing(a, 1, "CMC_MultiArray_Runner::count 0x10070760")) return Value::ofInt(0);
        // getParameter 0 once, before the count (rikn 0x1007076e, riwc 0x10086a5b, ric 0x1007f84b)
        const Value p0 = a[0];
        int n = 0;
        if (totalCells > 0 && noTable("CMC_MultiArray::count 0x1006fe10 (no table)")) return Value::ofInt(0);
        for (auto& [idx, v] : cells)
            if (idx < totalCells && v.equals(p0)) n++;
        return Value::ofInt(n);
    }
    if (m == "LOAD") {
        if (missing(a, 1, "CMC_MultiArray_Runner::load 0x10070940")) return {};
        return load(a[0].toStr()), Value{};
    }
    if (m == "SAVE") {
        if (missing(a, 1, "CMC_MultiArray_Runner::save 0x10070990")) return {};
        return save(a[0].toStr()), Value{};
    }
    return Object::call(ctx, m, a);
}

// ---- GROUP --------------------------------------------------------------------

// CMC_Groupped::CMC_Groupped 0x10003e36: marker -1
Group::Group(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TGroup) {
    if (e) initHandlers(c, e);
}

Group::Group(Container* c, std::string name) : Object(c, std::move(name), TGroup) {}

// CMC_Groupped::clone 0x10006988: the same member list
std::unique_ptr<Object> Group::cloneObject() {
    auto g = std::make_unique<Group>(container_, std::string());
    g->members = members;
    return g;
}

Object* Group::live(const Member& m) const {
    if (!m.where) return nullptr;
    Object* o = m.where->getObject(m.name);
    return o == m.obj ? o : nullptr;
}

CxBuf Group::toStringBuf() const {
    // risp: CMC_Groupped's vt 0x14 is CXObject::toString 0x10046e20
    if (engine::game().objectToString) return Object::toStringBuf();
    CxBuf acc = cxOfText("");
    for (size_t i = 0; i < members.size(); i++) {
        if (i > 0) cxAppendCStr(acc, ",");
        Object* o = live(members[i]);
        if (!o) {
            // the dll calls through the freed member's vtable
            if (strictMode()) strictCrash("CMC_Groupped::toString 0x10060c70 (a member deleted since)");
            continue;
        }
        cxAppend(acc, o->toStringBuf());
    }
    return acc;
}

void Group::append(Object* o, Container* where) {
    staleSync();
    members.push_back({o, o->name(), where});
    staleAdd();
}

void Group::addGone(Object* o) {
    for (auto& x : members)
        if (x.obj == o && live(x)) return;
    // no container: live() never answers it
    staleSync();
    members.push_back({o, std::string(), nullptr});
    staleAdd();
}

void Group::add(Object* o, Container* where) {
    for (auto& x : members)
        if (x.obj == o && live(x)) return;
    append(o, where);
}

std::vector<std::string> Group::names() const {
    std::vector<std::string> out;
    for (auto& x : members) out.push_back(x.name);
    return out;
}

// the CMC_Runner methods every runner's table starts with (CMC_Runner::prepareMthHashSet 0x10004a48)
static bool isRunnerBase(const std::string& m) {
    static const std::set<std::string> base = {
        "SEND", "ADDTOGROUP", "ADDTOARRAY", "GETNAME", "CLONE", "ADDBEHAVIOUR", "GETCLONEINDEX", "MSGBOX",
        "RESETCLONES", "REMOVEBEHAVIOUR", "REMOVEBEHAVIOURFORCE", "REMOVEALLBEHAVIOURS", "GETCLONESNO", "OVERIDESIGNALS"};
    return base.count(m) > 0;
}

// CMC_Groupped_Runner::run(CXString) 0x100611c0: the group's own methods (table 0x100036a2,
// cases in run 0x10005434), anything else goes to every member through its type's runner
// and the result is null
Value Group::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    // risp's runner by name (GameProfile::runnerOverrideColl, game_coll_risp.cpp); null or false for the others
    if (auto own = engine::game().runnerOverrideColl)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    Container* c = ctx.cont ? ctx.cont : container_;
    // the group's own cases read their arguments as they go; anything else goes to every member with the
    // vector as it is, "[...]" ones still to be calculated by each member's runner
    auto argInt = [&](size_t i) { return i < a.size() ? a[i].toInt() : 0; };
    auto byName = [&](size_t i) -> Object* { return c && i < a.size() ? c->getObject(a[i].toStr()) : nullptr; };
    int size = (int)members.size();

    // add 0x100015b9: names looked up in the calling container, each object once (0x1000306c)
    if (m == "ADD") {
        for (size_t i = 0; i < a.size(); i++)
            if (Object* o = byName(i)) add(o, c);
        return {};
    }
    // remove 0x1000103c -> 0x10007a27: the object's first entry
    if (m == "REMOVE") {
        if (missing(a, 1, "CMC_Groupped_Runner::remove 0x10061020")) return {};
        // CXVector::remove (rikn 0x1002d2c0, riwc 0x100ebdd0): the slots after it one down, the old last pointer left
        // in slot [size] (collections_block.cpp)
        if (Object* o = byName(0))
            for (size_t k = 0; k < members.size(); k++)
                if (members[k].obj == o) {
                    removeMemberAt(k);
                    break;
                }
        return {};
    }
    // run case 3: removeAll 0x10002f40 (CXVector::removeAll: the count 0, riu / risp clear the slots first)
    if (m == "REMOVEALL") return staleRemoveAll(), Value{};
    // getSize 0x10001217
    if (m == "GETSIZE") return Value::ofInt(size);
    // getName 0x100026e4: the name of member i (get 0x100018cf checks i < size only), null
    // past the end. without an argument the dll reads past the vector; the group's own name here
    if (m == "GETNAME") {
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Groupped_Runner::getName 0x10061140");
            return Value::ofStr(name_);
        }
        int i = argInt(0);
        if (i >= size) return {};
        if (i < 0) {
            if (strictMode()) strictCrash("CMC_Groupped::get 0x10060aa0");
            return {};
        }
        return Value::ofStr(members[i].name);
    }
    // next 0x10061390 / prev 0x10061300: an argument is read (getValue, then flushed) and dropped;
    // the step is always 1 (0x100613d5 / 0x10061345 PUSH 0x1 to vt 0xa4 / 0xa0; riwc 0x100755bc,
    // ric 0x1007069c, riu 0x10051860 the same). the marker wraps; the member's name. an empty group
    // loops forever in the dll
    if (m == "NEXT" || m == "PREV") {
        if (!a.empty()) (void)argInt(0);
        const int n = 1;
        if (members.empty()) {
            if (strictMode()) dllHang();
            return Value::ofStr("");
        }
        if (m == "NEXT") {
            marker += n;
            while (marker >= size) marker -= size;
        } else {
            marker -= n;
            while (marker < 0) marker += size;
        }
        // prev N 0x10060ae0 (riwc 0x100485b0, ric 0x1006fd50, riu 0x10051160) reads the slot unchecked: a marker
        // left at or past the size by a REMOVE (the step is 1, so only PREV gets there) reads the old last member
        // CXVector::remove left there, an object still alive whose name the runner gives
        if (marker >= size && marker >= 0) {
            staleSync();
            const Member* st = staleAt(marker);
            Object* o = st ? live(*st) : nullptr;
            if (!o) {
                if (strictMode()) strictCrash("CMC_Groupped::prev 0x10060ae0 (a slot with no live member)");
                return Value::ofStr("");
            }
            return Value::ofStr(st->name);
        }
        if (marker < 0) {
            if (strictMode()) strictCrash("CMC_Groupped::next/prev");
            return Value::ofStr("");
        }
        return Value::ofStr(members[marker].name);
    }
    // addClones 0x10004773 -> 0x10003436: (name[, from = 1][, to = clone count]) of an object in
    // the calling container; NAME_i looked up in the group's own container, appended without
    // the duplicate check of ADD
    if (m == "ADDCLONES") {
        if (missing(a, 1, "CMC_Groupped_Runner::addClones 0x10060e90")) return {};
        // getParameterString 0 once (the name kept), getObject; a missing object returns with 1 and 2 never read
        // (0x10060f10). the clone count (getClonesNo, vt 0x3c) is read before argument 1 and 2 are
        const std::string name = a[0].toStr();
        Object* o = c ? c->getObject(name) : nullptr;
        if (!o) return {};
        const int clones = o->cloneCount;
        int from = a.size() > 1 ? argInt(1) : 1;
        int to = a.size() > 2 ? argInt(2) : clones;
        Container* own = container_ ? container_ : c;
        for (int i = from; i <= to; i++)
            if (Object* k = own ? own->getObject(name + "_" + std::to_string(i)) : nullptr) append(k, own);
        return {};
    }
    // resetMarker 0x1000277a / getMarkerPos 0x100015cd / setMarkerPos 0x10003f62 (-1 .. size-1)
    if (m == "RESETMARKER") return marker = -1, Value{};
    if (m == "GETMARKERPOS") return Value::ofInt(marker);
    if (m == "SETMARKERPOS") {
        if (missing(a, 1, "CMC_Groupped_Runner::setMarkerPos 0x10061420")) return {};
        int p = argInt(0);
        if (p < -1) p = -1;
        if (size <= p) p = size - 1;
        marker = p;
        return {};
    }
    // getNameAtMarker 0x10005e48: get(marker) then getName; -1 reads before the list and past
    // the end is a null object, both crash in the dll ("" here)
    if (m == "GETNAMEATMARKER") {
        if (marker < 0 || marker >= size) {
            if (strictMode()) strictCrash("CMC_Groupped_Runner::getNameAtMarker 0x100614c0");
            return Value::ofStr("");
        }
        return Value::ofStr(members[marker].name);
    }
    // contains 0x10004345: the named object of the calling container
    if (m == "CONTAINS") {
        if (missing(a, 1, "CMC_Groupped_Runner::contains 0x10061e70")) return Value::ofBool(false);
        Object* o = byName(0);
        bool in = false;
        if (o)
            for (auto& x : members)
                if (x.obj == o) in = true;
        return Value::ofBool(in);
    }
    // cases 12 / 13 and the CMC_Runner table stay with the group
    if (isRunnerBase(m)) return Object::call(ctx, m, a);
    return sendToMembers(ctx, m, a);
}

// CMC_Groupped_Runner::run(CXString): a name the group's table does not resolve goes to every member
Value Group::sendToMembers(script::Ctx& ctx, const std::string& m, script::Args& a) {
    for (auto& x : std::vector<Member>(members)) {
        Object* o = live(x);
        if (!o) {
            // the dll keeps the pointer of a deleted member and calls through it
            if (strictMode()) strictCrash("CMC_Groupped_Runner::run 0x100611c0");
            continue;
        }
        // each member goes through its runner's run by name (vtable +0x48), which the dll
        // trace shows as a run line; a member group goes to this run again, no line. every member gets the
        // group's own vector: its runner reads (and calculates) the arguments again
        if (o->type() != TGroup && dllTraceOn()) dllTrace("run", o->name() + "^" + m);
        runMethod(*o, ctx, m, a);
    }
    return {};
}

// ---- CNVLOADER ------------------------------------------------------------------

void cnvLoaderLoad(Container* c, const std::string& file) {
    engine::Engine* en = c ? c->engine() : nullptr;
    if (!en) return;
    auto data = platform::vfs().read(engine::resolveFile(file, c->fileDir()));
    if (!data) return;
    auto f = std::make_shared<script::CnvFile>(script::parseCnv(*data));
    if (c->getObject(file) || f->elements.empty()) return;
    en->keepDef(c, f);
    platform::noteBoard(file);  // the debug texts' board (platform/board.h)
    // CMC_CNVLoader::load 0x100065dc: the group first, then element by element in file order:
    // CMC_ObjectsContainer::resolve 0x100239c0 makes the object (its "{...}" behaviours land in
    // the scene as it is built) and adds to the group, for every name of its getBehavioursList,
    // the beh_ behaviours of that exact key (getBehaviour 0x10004a4d); then init (vtable 0x28),
    // addObject (0xa4), the object into the group, its getTmpBehList 0x10004f52 after it
    // (CMC_Groupped::add 0x1000306c skips what is there). the group is added last
    auto g = std::make_unique<Group>(c, file);
    g->madeTemps = script::tempIds();
    for (auto& e : f->elements) {
        auto o = en->create(c, e.get());
        if (!o) continue;
        o->def = e.get();
        for (auto& sig : o->signalNames())
            if (const auto* hs = o->handlersFor(sig))
                for (auto& h : *hs) {
                    if (!h.obj) {
                        // getName on a null entry
                        if (strictMode()) strictCrash("CMC_ObjectsContainer::resolve 0x100239c0 (null behaviour entry)");
                        continue;
                    }
                    if (script::startsWith(h.obj->name(), "beh_")) g->add(h.obj, c);
                }
        Object* p = o.get();
        p->init();
        c->adopt(std::move(o));
        g->add(p, c);
        // CMC_Groupped::add 0x1006fbb0 (ric) is the vector's contains and add of the pointer, no field read: a
        // behaviour deleted since it was listed (a property's "{...}" twice, ric's ALCHEMY.CNV ANNDODO: the second
        // one's addObject deletes the first) goes in as a member that is gone, its name not read
        for (auto& b : p->tmpBehList()) {
            if (Object::alive(b.p, b.uid)) g->add(b.p, c);
            else g->addGone(b.p);
        }
    }
    c->adopt(std::move(g));
}

// removeObject (vcall +0xa0 on the container), done(false), delete
static void dropObject(Container* c, Object* o) {
    Container* owner = c->contains(o) ? c : o->container();
    std::unique_ptr<Object> own = owner ? owner->removeObject(o) : nullptr;
    o->done();
}

void cnvLoaderRelease(Container* c, const std::string& name) {
    if (!c) return;
    Object* go = c->getObject(name);
    if (!go) return;
    platform::releaseBoard(name);  // the debug texts' board (platform/board.h)
    auto* g = dynamic_cast<Group*>(go);
    if (!g) {
        // getList on another type reads its fields as a vector
        if (strictMode()) strictCrash("CMC_CNVLoader::release 0x1004eb10");
        return;
    }
    // behaviours first, out of the list too. a member's handlers keep them (its beh_ ones are in the group):
    // its done below raises ONDONE through the deleted behaviour, see Object::onSignalTail and riwc's onSignal
    for (auto& x : std::vector<Group::Member>(g->members)) {
        Object* o = g->live(x);
        if (!o || o->type() != TBehaviour) continue;
        for (auto it = g->members.begin(); it != g->members.end(); ++it)
            if (it->obj == o) {
                g->members.erase(it);
                break;
            }
        dropObject(c, o);
    }
    // then each member's clones NAME_1 .. NAME_n and the member
    for (auto& x : std::vector<Group::Member>(g->members)) {
        Object* o = g->live(x);
        if (!o) continue;
        for (int i = 1; i <= o->cloneCount; i++)
            if (Object* k = c->getObject(o->name() + "_" + std::to_string(i))) dropObject(c, k);
        dropObject(c, o);
    }
    // the group last: removeObject and delete, no done (CMC_CNVLoader::release 0x1004eb10)
    Container* owner = c->contains(g) ? c : g->container();
    std::unique_ptr<Object> own = owner ? owner->removeObject(g) : nullptr;
}

}
