#include "objects/structure.h"

#include "engine/game.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <algorithm>

namespace bloomoo::objects {

// CMC_Structure(container, element) N 0x10091350 / W 0x100917e0: FIELDS through a CStringTokenizer
// on "," (no trim); per piece the field variable is named element name + "_" + Left(Find('<')) and
// the type is Mid(Find('<') + 1, Find('>')), both Finds from 0. a piece without '<' is Left(-1)
// (a negative count: the dll's strncpy runs off the heap), one without '>' a Mid to -1
Structure::Structure(Container* c, std::string name, const std::string& spec) : Object(c, std::move(name), TStructure) {
    for (const std::string& piece : script::tokenize(spec, ",")) {
        const script::XStr p = script::xOf(piece);
        const size_t ltp = piece.find('<'), gtp = piece.find('>');
        const int lt = ltp == std::string::npos ? -1 : (int)ltp;
        const int gt = gtp == std::string::npos ? -1 : (int)gtp;
        const std::string fname = name_ + "_" + script::xLeft(p, lt).text;
        const std::string type = script::xMid(p, (int)((unsigned)lt + 1u), gt).text;
        declare(fname, type);
    }
}

// declare 0x10003558: BOOL / DOUBLE / INTEGER / STRING (case ignored); any other type
// declares nothing
void Structure::declare(const std::string& fieldName, const std::string& type) {
    VType t;
    if (script::equalsIgnoreCase(type, "BOOL")) t = VType::Bool;
    else if (script::equalsIgnoreCase(type, "DOUBLE")) t = VType::Dbl;
    else if (script::equalsIgnoreCase(type, "INTEGER")) t = VType::Int;
    else if (script::equalsIgnoreCase(type, "STRING")) t = VType::Str;
    else return;
    auto v = std::make_shared<Variable>(container_, fieldName, t);
    v->setRaw(Value::ofInt(0).convert(t));
    if (t == VType::Str) v->setRaw(Value::ofStr(""));
    fields.push_back({fieldName, std::move(v)});
}

// the entry's ST|F goes through getField(CXString) too (entry ctor 0x10042af0, run 0x10043b60)
Variable* Structure::field(const std::string& fieldName) const { return getField(fieldName); }

// STRUCT_FIELD after its last '_' is the field name's own last part
static std::string lastPart(const std::string& fieldName) {
    size_t p = fieldName.rfind('_');
    return p == std::string::npos ? fieldName : fieldName.substr(p + 1);
}

Variable* Structure::getField(const std::string& fieldName) const {
    touchFields("CMC_Structure::getField 0x10090d90 (a REMOVEALL freed the mapped fields)");
    for (auto& f : fields)
        if (lastPart(f.name) == fieldName) return f.var.get();
    return nullptr;
}

// clone N 0x10090750 / W 0x10090be0 (same): new CMC_Structure(the name), then per field
// declare(getName, typeToString(getType)) on the copy (vt 0xec), then the source field's vt 0xa0
// set with the source field itself (lst 0x10090816: [EBX + 0x50], EBX the source), so the copy
// keeps the declare defaults (BOOL false, DOUBLE 0.0, INTEGER 0, STRING "")
std::unique_ptr<Structure> Structure::cloneStruct(Container* c, const std::string& name) const {
    auto s = std::make_unique<Structure>(c, name);
    for (auto& f : fields) {
        s->declare(f.name, typeToString((int)f.var->vtype()));
        f.var->set(f.var->value());
    }
    return s;
}

// flush 0x10001253 (own fields deleted unless mapped), then the other's field pointers
void Structure::archive(XArchive& ar) {
    serializeBase(ar);
    uint8_t ini = toIni ? 1 : 0, nn = netNotify ? 1 : 0;
    if (ar.storing) {
        ar.putBool(ini);
        ar.putBool(nn);
        return;
    }
    ar.getBool(ini);
    ar.getBool(nn);
    toIni = ini != 0;
    netNotify = nn != 0;
}

void Structure::map(const Structure& other) {
    fields.clear();
    for (auto& f : other.fields) fields.push_back(f);
    mapped = true;
    dangling = false;
}

// a cursor whose rows CMC_Database::removeAll N 0x10050b70 deleted keeps their field pointers
// until the next map: every vt call on one is on freed memory. kept alive here
void Structure::touchFields(const char* fn) const {
    if (dangling && !fields.empty() && strictMode()) strictCrash(fn);
}

// the other's fields are read by index without a count check
void Structure::setFrom(const Structure& other) {
    touchFields("CMC_Structure::set 0x100912a0 (a REMOVEALL freed the mapped fields)");
    other.touchFields("CMC_Structure::set 0x100912a0 (a REMOVEALL freed the other's fields)");
    for (size_t i = 0; i < fields.size(); i++) {
        if (i >= other.fields.size()) {
            if (strictMode()) strictCrash("CMC_Structure::set 0x100912a0");
            break;
        }
        fields[i].var->set(other.fields[i].var->value());
    }
}

// each piece goes to the next field's fromString (no signal); a piece past the last field
// writes through a garbage pointer in the dll
void Structure::fromString(const std::string& line) {
    size_t i = 0;
    for (const std::string& tok : script::tokenize(line, "|\n")) {
        if (tok.empty()) continue;
        if (i >= fields.size()) {
            if (strictMode()) strictCrash("CMC_Structure::fromString 0x10091130");
            break;
        }
        fields[i++].var->setRaw(Value::ofStr(tok));
    }
}

void Structure::clearFields() {
    for (auto& f : fields) f.var->clear();
}

bool Structure::equals(const Object& other) const {
    if (other.type() != TStructure) return false;
    const auto* o = dynamic_cast<const Structure*>(&other);
    if (!o) return false;
    for (size_t i = 0; i < fields.size(); i++) {
        if (i >= o->fields.size()) {
            // the other's vector read past its count
            if (strictMode()) strictCrash("CMC_Structure::equals 0x10090b80 (past the other's fields)");
            return false;
        }
        if (!fields[i].var->value().equals(o->fields[i].var->value())) return false;
    }
    return true;
}

void Structure::setDefaultFields(const Value& v) {
    for (auto& f : fields) f.var->setDefault(v);
}

void Structure::resetIniFields() {
    for (auto& f : fields) f.var->resetIni();
}

void Structure::store(std::string& d) const {
    for (auto& f : fields) storeValue(d, f.var->value());
}

void Structure::restore(const std::string& d, size_t& off) {
    for (auto& f : fields) {
        Value v;
        uint32_t dw = 0;
        restoreValue(d, off, f.var->vtype(), v, &dw);
        f.var->setRaw(v);
        // CMC_Bool::restore (riwc 0x1007de70): the default byte too, so RESETINI after it gives the dword's byte 1
        if (f.var->vtype() == VType::Bool) f.var->restoreBoolDword(dw);
    }
}

// ---- the CXString block (Difference 4) ----

// a byte the dll writes; outside the block it lands on the heap
static void cxPut(CxBuf& a, int at, int byte) {
    if (at < 0 || at >= (int)a.block.size()) {
        a.foreign = true;
        return;
    }
    a.block[at] = byte;
}

static void cxPutText(CxBuf& a, int at, const std::string& t) {
    for (size_t i = 0; i < t.size(); i++) cxPut(a, at + (int)i, (unsigned char)t[i]);
    cxPut(a, at + (int)t.size(), 0);
}

// strlen over the block: a heap byte before the NUL is read as it is in the dll (here: the end)
static int cxStrlen(CxBuf& a) {
    for (int i = 0; i < (int)a.block.size(); i++) {
        if (a.block[i] == 0) return i;
        if (a.block[i] < 0) {
            a.foreign = true;
            return i;
        }
    }
    a.foreign = true;
    return (int)a.block.size();
}

// strcpy of the text into a new block of n bytes (the heap's own after it)
static CxBuf cxRegrow(CxBuf& a, int cap, int n) {
    CxBuf r;
    r.block.assign((size_t)n, -1);
    r.cap = cap;
    r.len = a.len;
    const int t = cxStrlen(a);
    for (int i = 0; i < t; i++) cxPut(r, i, a.block[i]);
    cxPut(r, t, 0);
    r.foreign = r.foreign || a.foreign;
    return r;
}

// CXString(char*) 0x1000efd0: the capacity xCapOf gives, the text and its NUL
CxBuf cxOfText(const std::string& text, int len, int cap) {
    CxBuf r;
    r.cap = cap;
    r.len = len;
    // CXString(const&) 0x10005781 mallocs the capacity and strcpy's the text: the bytes after it
    // are the new block's own
    r.block.assign((size_t)std::max(cap, (int)text.size() + 1), -1);
    cxPutText(r, 0, text);
    return r;
}

// operator+=(CXString&): the sum fits under the capacity: the other's text where the game puts it,
// +4 grows by the other's +4. else a block of sum + 0x21, capacity sum + 0x20, strcpy, strcat
void cxAppend(CxBuf& a, const CxBuf& o) {
    CxBuf oc = o;
    const int ot = cxStrlen(oc);
    std::string otext;
    for (int i = 0; i < ot; i++) otext += (char)oc.block[i];
    a.foreign = a.foreign || oc.foreign;
    const int sum = a.len + o.len;
    if (sum < a.cap) {
        const int at = engine::game().cxAppendAt(a);
        if (at < 0) a.foreign = true;
        cxPutText(a, at < 0 ? -at - 1 : at, otext);
        a.len = sum;
        return;
    }
    CxBuf r = cxRegrow(a, sum + 0x20, sum + 0x21);
    cxPutText(r, cxStrlen(r), otext);
    r.len = sum;
    a = std::move(r);
}

// operator+=(char) N 0x100fcad0 / W 0x100fd350 (the same): under capacity - 2 the byte at +4 and a
// NUL after it; else the capacity doubles, a block of it + 1, strcpy, then the byte at +4
void cxAppendChar(CxBuf& a, char c) {
    if (a.len < a.cap - 2) {
        cxPut(a, a.len, (unsigned char)c);
        a.len++;
        cxPut(a, a.len, 0);
        return;
    }
    CxBuf r = cxRegrow(a, a.cap * 2, a.cap * 2 + 1);
    cxPut(r, r.len, (unsigned char)c);
    r.len++;
    cxPut(r, r.len, 0);
    a = std::move(r);
}

// operator+=(char*): +4 plus strlen at the capacity or more: a block of it + 0x21, strcpy, strcat,
// and +4 becomes the new block's strlen (the padding is gone); else strcpy at +4
void cxAppendCStr(CxBuf& a, const std::string& p) {
    const int n = (int)std::string(p.c_str()).size();
    const int nl = a.len + n;
    if (a.cap <= nl) {
        CxBuf r = cxRegrow(a, nl + 0x20, nl + 0x21);
        cxPutText(r, cxStrlen(r), p.c_str());
        r.len = cxStrlen(r);
        a = std::move(r);
        return;
    }
    cxPutText(a, a.len, p.c_str());
    a.len = nl;
}

CxBuf cxOfText(const std::string& text) {
    const int n = (int)std::string(text.c_str()).size();
    return cxOfText(text.c_str(), n, script::xCapOf(n));
}

std::string cxText(CxBuf& a) {
    const int t = cxStrlen(a);
    std::string out;
    for (int i = 0; i < t; i++) out += (char)a.block[i];
    return out;
}

// CMC_Object::toString 0x10078df0: CXString(const&) of the name, its length and capacity kept
CxBuf Object::toStringBuf() const {
    // risp: CXObject::toString 0x10046e20, the class name and "\n"
    if (const char* t = engine::game().objectToString) return cxOfText(t);
    return cxOfText(name_);
}

std::string Object::toString() const {
    CxBuf b = toStringBuf();
    std::string t = cxText(b);
    if (b.foreign && strictMode()) strictCrash("toString (vt 0x1c): the text runs into heap bytes");
    return t;
}

// the variables' vt 0x1c: a CMC_String gives a copy of +0x50 (its +4 and +8), the others their
// number's text (CMC_Bool 0x10045f30, CMC_Double 0x100530b0, CMC_Integer 0x100685b0, CMC_String
// 0x1008fcb0)
CxBuf Variable::toStringBuf() const {
    const Value v = value();
    const std::string text = v.toStr();
    return v.type == VType::Str
               ? cxOfText(text, (int)text.size() + v.padLen, v.xcap ? v.xcap : script::xCapOf((int)text.size() + v.padLen))
               : cxOfText(text, (int)text.size(), script::xCapOf((int)text.size()));
}

std::string cxBytes(CxBuf& a) {
    std::string out;
    out.reserve((size_t)std::max(a.len, 0));
    for (int i = 0; i < a.len; i++) {
        int b = i < (int)a.block.size() ? a.block[i] : -1;
        if (b < 0) {
            a.foreign = true;
            b = 0;
        }
        out += (char)b;
    }
    return out;
}

CxBuf Structure::toBuffer() const {
    CxBuf acc = cxOfText("", 0, script::xCapOf(0));
    for (size_t i = 0; i < fields.size(); i++) {
        // each field's vt 0x1c
        cxAppend(acc, fields[i].var->toStringBuf());
        if (i + 1 < fields.size()) cxAppendChar(acc, '|');
    }
    return acc;
}

std::string Structure::toString() const {
    std::string s;
    for (size_t i = 0; i < fields.size(); i++) {
        s += fields[i].var->value().toStr();
        if (i + 1 < fields.size()) s += '|';
    }
    return s;
}

// CMC_Structure_Runner::run 0x10003102: SET 1, SETFIELD 2, GETFIELD 3, the rest CMC_Runner
Value Structure::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "SET" || m == "SETFIELD" || m == "GETFIELD")
        touchFields("CMC_Structure_Runner 0x10091990 (a REMOVEALL freed the mapped fields)");
    // set 0x10005ee3: fewer than two arguments name another structure (vcall set 0x10003c97),
    // more set the fields in order (setField(int) 0x100019d3, no count check)
    if (m == "SET") {
        if (a.size() >= 2) {
            for (size_t i = 0; i < a.size(); i++) {
                if (i >= fields.size()) {
                    if (strictMode()) strictCrash("CMC_Structure::setField 0x10090f50");
                    break;
                }
                fields[i].var->set(a[i]);
            }
            return {};
        }
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Structure_Runner::set 0x10091760");
            return {};
        }
        Object* o = ctx.cont ? ctx.cont->getObject(a[0].toStr()) : nullptr;
        if (auto* s = dynamic_cast<Structure*>(o)) setFrom(*s);
        // another object type has its own vcall +0xa0 (a variable's set takes this structure)
        else if (o && strictMode()) strictCrash("CMC_Structure_Runner::set 0x10091760");
        return {};
    }
    // setField 0x100014a1 -> 0x10002392: getField(name)->set(value), a missing name is a
    // call through null
    if (m == "SETFIELD") {
        if (a.size() < 2) {
            if (strictMode()) strictCrash("CMC_Structure_Runner::setField 0x10091870");
            return {};
        }
        // getParameterString 0, then getParameter 1, both before the field is looked up (0x1009187e / 0x1009188a)
        const std::string name = a[0].toStr();
        const Value v = a[1];
        if (Variable* f = getField(name)) f->set(v);
        else if (strictMode()) strictCrash("CMC_Structure::setField 0x10090f80");
        return {};
    }
    // getField 0x100041bf: an INTEGER argument indexes the fields (getField(int) 0x10006e47),
    // anything else is a name; the result is a copy (copyVariable 0x10003f12). a missing
    // name or index dereferences null / garbage in the dll, null here
    if (m == "GETFIELD") {
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Structure_Runner::getField 0x100918d0");
            return {};
        }
        // getParameter 0 (0x100918e1): an INTEGER is the index; anything else is read again with
        // getParameterString 0 (0x1009191b), an expression calculated a second time
        const Value p0 = a[0];
        if (p0.type == VType::Int) {
            int i = p0.i;
            if (i >= 0 && i < (int)fields.size()) return fields[i].var->value();
            if (strictMode()) strictCrash("CMC_Structure::getField(int) 0x10090d70");
            return {};
        }
        if (Variable* f = getField(a[0].toStr())) return f->value();
        if (strictMode()) strictCrash("CMC_VariableFactory::copyVariable 0x1009f280 on null");
        return {};
    }
    return Object::call(ctx, m, a);
}

// CXString::operator+=(CXString&) 0x100fc8e0 (RiKN): the other's text is copied to buffer + +4, so
// a padded string's padding stays between the two texts. built for every game, so a build of one game
// links it
int cxAppendAtRikn(const CxBuf& acc) { return acc.len; }

}
