#include "objects/variable.h"

#include "engine/game.h"
#include "engine/paths.h"
#include "engine/random.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/msvcr80_atan.h"
#include "objects/net.h"
#include "objects/x87_math.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <cmath>
#include <cstring>

namespace bloomoo::objects {

using namespace script;

static int typeOf(VType t) { return (int)t; }

// ---- ini (CConfig 0x10005ddf GetString / 0x10001ca3 PutString) -----------------

// GetString(key, "MAIN") of a CConfig on that file, "" when missing
static std::string iniMainOf(const std::string& file, const std::string& key) {
    std::string name;
    if (auto d = platform::vfs().readPlain(file)) {
        bool main = false;
        for (std::string line : tokenize(*d, "\r\n")) {
            line = allTrim(line);
            if (!line.empty() && line[0] == '[') {
                main = equalsIgnoreCase(line, "[MAIN]");
                continue;
            }
            size_t eq = line.find('=');
            if (main && eq != std::string::npos && equalsIgnoreCase(allTrim(line.substr(0, eq)), key))
                name = allTrim(line.substr(eq + 1));
        }
    }
    return name;
}

// Rex5.exe WinMain 0x407380 reads PRODUCT (and ROOTPATH) from the start-up folder's Bloomoo.ini;
// PRODUCT non-empty: SHGetSpecialFolderPathA(CSIDL_APPDATA) + "\AidemMedia\" (0x40ab30) + PRODUCT
// + "\" (0x40a710) made (MakeSureDirectoryPathExists), CopyFileA("Bloomoo.ini", that + "Bloomoo.ini",
// TRUE): copied once, never over a copy there. the port's AppData is the save folder's appdata
std::string productFolder() {
    if (!engine::game().exeProduct) return "";
    std::string p = iniMainOf("bloomoo.ini", "PRODUCT");
    if (p.empty()) return "";
    return platform::Vfs::normalize("appdata/aidemmedia/" + p);
}

// CopyFileA(src, dst, TRUE) into the product folder, made first
static void copyOnce(const std::string& src, const std::string& dst) {
    auto& v = platform::vfs();
    size_t s = dst.rfind('/');
    if (s != std::string::npos) v.putDir(dst.substr(0, s));
    if (v.has(dst)) return;
    if (auto d = v.readPlain(src)) v.writePlain(dst, *d, true);
}

// nemo.exe's CConfig on Bloomoo.ini (0x407b9e): GetString(key, "MAIN"), "" when missing. Rex5
// with a PRODUCT reads TITLE, ICON, INI and SUBDIR from the product folder's copy
std::string bloomooIniMain(const std::string& key) {
    std::string pf = productFolder();
    if (pf.empty() || key == "PRODUCT" || key == "ROOTPATH") return iniMainOf("bloomoo.ini", key);
    std::string copy = pf + "/bloomoo.ini";
    copyOnce("bloomoo.ini", copy);
    return iniMainOf(copy, key);
}

// nemo.exe reads [MAIN] INI from Bloomoo.ini, "Bloomoo.ini" when the key is empty
std::string iniName() {
    // an exe that names its ini itself reads no Bloomoo.ini (ric: Czarodzieje.exe WinMain 0x406bf0)
    if (const char* fixed = engine::game().exeIni) return platform::Vfs::normalize(fixed);
    std::string name = bloomooIniMain("INI");
    if (name.empty()) name = "Bloomoo.ini";
    return platform::Vfs::normalize(name);
}

// the CApplication ctor N 0x10017650: CConfig(CWindow::rootPath + INI). W 0x100176e0 with a
// product: the folder made, CopyFileA(rootPath + "\" + INI (0x10017986: rootPath ends in "\",
// so the name has two), the folder + INI, TRUE), CConfig on the copy
std::string iniFile() {
    std::string name = iniName();
    std::string pf = productFolder();
    if (pf.empty()) return name;
    std::string copy = platform::Vfs::normalize(pf + "/" + name);
    copyOnce(name, copy);
    return copy;
}

namespace {
struct IniLine {
    std::string text;
    std::string section;  // section the line belongs to, "" before the first header
    std::string key;      // set for key=value lines
};

std::vector<IniLine> iniRead() {
    std::vector<IniLine> out;
    auto d = platform::vfs().readPlain(iniFile());
    if (!d) return out;
    std::string sec;
    size_t i = 0;
    while (i < d->size()) {
        size_t j = d->find('\n', i);
        std::string line = d->substr(i, j == std::string::npos ? std::string::npos : j - i);
        i = j == std::string::npos ? d->size() : j + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        IniLine l{line, sec, ""};
        std::string t = allTrim(line);
        if (!t.empty() && t[0] == '[') {
            size_t e = t.find(']');
            sec = t.substr(1, e == std::string::npos ? std::string::npos : e - 1);
            l.section = sec;
        } else if (size_t eq = t.find('='); eq != std::string::npos && t[0] != ';') {
            l.key = allTrim(t.substr(0, eq));
        }
        out.push_back(std::move(l));
    }
    return out;
}
}

// GetPrivateProfileStringA(section, key, "", buf, 0x2800, file): sections and keys ignore case
// BLOOMOO_TRACEINI (checks): a line per ini read and write, "ini: get|put [SECTION] KEY=VALUE"
static bool traceIni() {
    static const bool on = std::getenv("BLOOMOO_TRACEINI") != nullptr;
    return on;
}

std::string iniGet(const std::string& section, const std::string& key) {
    std::string v;
    for (auto& l : iniRead())
        if (!l.key.empty() && equalsIgnoreCase(l.section, section) && equalsIgnoreCase(l.key, key)) {
            std::string t = allTrim(l.text);
            v = allTrim(t.substr(t.find('=') + 1));
            if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
            v = v.substr(0, 0x27ff);
            break;
        }
    if (traceIni()) std::fprintf(stderr, "ini: get [%s] %s=%s\n", section.c_str(), key.c_str(), v.c_str());
    return v;
}

// GetPrivateProfileIntA (wine's GetPrivateProfileIntW): the string as GetPrivateProfileString
// reads it, empty gives the default; else RtlUnicodeStringToInteger(base 0): blanks skipped, a
// sign, a 0b / 0o / 0x prefix, digits until the first other character, in 32 bits
int iniGetInt(const std::string& section, const std::string& key) {
    std::string v = iniGet(section, key);
    if (v.empty()) return 0;
    size_t i = 0;
    while (i < v.size() && (unsigned char)v[i] <= ' ') i++;
    bool neg = false;
    if (i < v.size() && (v[i] == '+' || v[i] == '-')) neg = v[i++] == '-';
    unsigned base = 10;
    if (i + 1 < v.size() && v[i] == '0') {
        if (v[i + 1] == 'b') base = 2, i += 2;
        else if (v[i + 1] == 'o') base = 8, i += 2;
        else if (v[i + 1] == 'x') base = 16, i += 2;
    }
    uint32_t r = 0;
    for (; i < v.size(); i++) {
        char c = v[i];
        unsigned d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99;
        if (d >= base) break;
        r = r * base + d;
    }
    return (int)(neg ? 0u - r : r);
}

// WritePrivateProfileStringA(section, key, value, file)
void iniPut(const std::string& section, const std::string& key, const std::string& value) {
    if (traceIni()) std::fprintf(stderr, "ini: put [%s] %s=%s\n", section.c_str(), key.c_str(), value.c_str());
    auto lines = iniRead();
    std::string entry = key + "=" + value;
    int lastInSection = -1;
    bool done = false;
    for (size_t i = 0; i < lines.size() && !done; i++) {
        if (!equalsIgnoreCase(lines[i].section, section) || (lines[i].key.empty() && lines[i].text.empty())) continue;
        if (!lines[i].key.empty() && equalsIgnoreCase(lines[i].key, key)) {
            lines[i].text = entry;
            done = true;
        }
        lastInSection = (int)i;
    }
    if (!done) {
        if (lastInSection < 0) {
            lines.push_back({"[" + section + "]", section, ""});
            lines.push_back({entry, section, key});
        } else {
            lines.insert(lines.begin() + lastInSection + 1, IniLine{entry, section, key});
        }
    }
    std::string out;
    for (auto& l : lines) out += l.text + "\r\n";
    platform::vfs().writePlain(iniFile(), out);
}

// ---- variables ------------------------------------------------------------------

Variable::Variable(Container* c, std::string name, VType t) : Object(c, std::move(name), typeOf(t)) {
    v_.type = t;
    def_.type = t;
    if (t == VType::Str) v_.xcap = 0x20;
}

// clone, vcall +0x18: CMC_Integer 0x100686a0, CMC_Bool 0x10046020, CMC_Double 0x10053240 are the ctor
// with the name, default 0, then the value. CMC_String 0x1008fd80 gives the value as default too.
// onChange on the copy finds no handler yet, clone(obj) 0x1000483b comes after
std::unique_ptr<Object> Variable::cloneObject() {
    auto c = std::make_unique<Variable>(container_, name_, v_.type);
    c->v_ = v_;
    if (v_.type == VType::Str) c->def_ = v_;
    return c;
}

// CMC_Variable::getBehavioursList 0x10003cb5
std::vector<std::string> Variable::signalNames() const {
    if (engine::game().variableNoNetChange) return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCHANGED", "ONBRUTALCHANGED"};
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCHANGED", "ONBRUTALCHANGED", "ONNETCHANGE"};
}

Value Variable::convertTo(const Value& v) const {
    Value r = v.convert(v_.type);
    // set copies the value alone (CMC_Integer::set 0x100688d0: +0x50), not what the argument named
    r.obj = nullptr;
    r.var = nullptr;
    r.flow = Flow::None;
    return r;
}

void Variable::take(const Value& v) {
    const int old = v_.xcap;
    v_ = convertTo(v);
    if (v_.type == VType::Str) {
        script::XStr dst;
        dst.cap = old;
        script::xAssign(dst, script::xOf(v_));
        v_.xcap = dst.cap;
    }
}

// CMC_Integer::set 0x1000753b, CMC_String 0x10005c77, CMC_Bool 0x100051be, CMC_Double 0x100024af
void Variable::set(const Value& v, bool tail) {
    Value old = v_;
    take(v);
    bool changed;
    switch (v_.type) {
    case VType::Int: changed = old.i != v_.i; break;
    case VType::Str: changed = old.s != v_.s; break;
    case VType::Bool: changed = old.b != v_.b; break;
    case VType::Dbl: changed = old.d != v_.d; break;
    default: changed = false;
    }
    // one frame less a signal: scripts nest here, a browser's stack counts frames
    [[clang::always_inline]] onChange(changed, tail);
}

// clear: int 0x10007216, string 0x10006f14, bool 0x10001fb4, double 0x10003963
void Variable::clear() {
    Value old = v_;
    bool changed = false;
    switch (v_.type) {
    case VType::Int: v_.i = 0; changed = old.i != 0; break;
    case VType::Str: v_.s.clear(); v_.padLen = 0; changed = !old.s.empty(); break;
    case VType::Bool: v_.b = false; changed = old.b != 0; break;
    case VType::Dbl: v_.d = 0.0; changed = old.d != 0.0; break;
    default: break;
    }
    onChange(changed);
}

// inc: int 0x1000501f, double 0x100047ff (+1.0), string 0x10005605 (nothing), bool 0x10007aea (swap)
void Variable::inc() {
    switch (v_.type) {
    case VType::Int: v_.i = (int)((unsigned)v_.i + 1u); onChange(true); break;
    case VType::Dbl: v_.d = x87::fadd(v_.d, 1.0); onChange(true); break;  // 0x10053205
    case VType::Bool: toggle(); break;
    default: break;
    }
}

// dec: int 0x100075bd (wraps), double 0x10004b60 (-1.0), string 0x100037e7 (nothing),
// bool 0x10006a87 (swap = toggle); int / double / bool signal onChange(true)
void Variable::dec() {
    switch (v_.type) {
    case VType::Int: v_.i = (int)((unsigned)v_.i - 1u); onChange(true); break;
    case VType::Dbl: v_.d = x87::fsub(v_.d, 1.0); onChange(true); break;  // 0x10053225
    case VType::Bool: toggle(); break;
    default: break;
    }
}

// CMC_Bool::restore rikn 0x100461e0, rikwa 0x10046630, riwc 0x1007de70, ric 0x10078e10, riu 0x100414b0 (folded with
// CMC_Integer::restore; risp has neither): ADD ECX,0x50 (riu 0x40) and >> int over the bool byte and the three after
// it, the default byte (resetINI reads +0x51, riu +0x41) among them
void Variable::restoreBoolDword(uint32_t dw) {
    v_.b = (unsigned char)dw;
    def_.b = (unsigned char)(dw >> 8);
    boolPad_ = (uint16_t)(dw >> 16);
}

// CMC_Bool::swap 0x10005aab
void Variable::toggle() {
    v_.b = !v_.b;
    onChange(true);
}

// resetINI: int 0x10006feb, string 0x10002608, bool 0x10002081, double 0x10002531
void Variable::resetIni() {
    if (!toIni) return;
    v_ = def_;
    onChange(true);
}

// CMC_Variable::onChange 0x10005457. the flags are CMC_Object+0x34 [3] / [4], set by
// addBehaviour for any name starting ONCHANGED / ONBRUTALCHANGED and kept by removeBehaviour
void Variable::onChange(bool changed, bool tail) {
    if (auto own = engine::game().variableOnChange) return own(*this, changed, tail);
    bool brutal = signalFlag("ONBRUTALCHANGED"), plain = signalFlag("ONCHANGED");
    // a signal is the end only with nothing to do after it
    const bool lastPart = tail && !(changed && toIni);
    if (brutal) {
        const bool last = lastPart && !(plain && changed);
        // the specific one with no handlers is a plain miss, it runs nothing
        if (!onSignalTail("ONBRUTALCHANGED^" + v_.toStr(), last)) onSignalTail("ONBRUTALCHANGED", last);
    }
    if (plain && changed) {
        if (!onSignalTail("ONCHANGED^" + v_.toStr(), lastPart)) onSignalTail("ONCHANGED", lastPart);
    }
    if (!changed) return;
    // TOINI (+0x4c): PutString(container name, variable name, toString()) on every change
    if (toIni) iniPut(container_ ? container_->name() : "", name_, v_.toStr());
    // NETNOTIFY (+0x4d, TOINI sets it too; N 0x1009a64c): the container's objects named NETSERVER
    // and NETCLIENT. a server whose CNetworkServer (+0x68) is started (+0x28) gets vtable 0xa4
    // sendVar("", this), else a client whose CNetworkClient (+0x64) is connected (+0x34). an object
    // of another type under the name is read at the same offsets in the dll: not a peer here, and
    // a stop in strict mode
    if (netNotify)
        if (auto own = engine::game().variableNetNotify) return own(*this);
    if (netNotify && container_) {
        Object* so = container_->getObject("NETSERVER");
        Object* co = container_->getObject("NETCLIENT");
        auto* srv = dynamic_cast<NetServer*>(so);
        auto* cli = dynamic_cast<NetClient*>(co);
        if (so && !srv && strictMode()) strictCrash("CMC_Variable::onChange 0x1009a674 (NETSERVER is no CMC_NetServer)");
        if (srv && srv->started) {
            srv->sendVar("", this);
            return;
        }
        if (!co) return;
        if (!cli) {
            if (strictMode()) strictCrash("CMC_Variable::onChange 0x1009a69e (NETCLIENT is no CMC_NetClient)");
            return;
        }
        if (cli->connected) cli->sendVar("", this);
    }
}

// CMC_Variable::init 0x10007a77: GetString(container, name); empty puts the current value,
// anything else goes through set (a string converted to the type)
void Variable::init() {
    // (a save state's start, scriptsSuspended: the value is the state's, and the ini is the save folder's own: no
    // default is written into it and nothing is read from it)
    if (toIni && !scriptsSuspended()) {
        std::string sec = container_ ? container_->name() : "";
        std::string s = iniGet(sec, name_);
        if (s.empty()) iniPut(sec, name_, v_.toStr());
        else set(Value::ofStr(s));
    }
    Object::init();
}

// raw layouts: int +0x50 value / +0x54 default, double +0x50 / +0x58, bool bytes +0x50 / +0x51,
// string a CXString at +0x50
static uint64_t dblBits(double d) {
    uint64_t u;
    std::memcpy(&u, &d, 8);
    return u;
}
static double bitsDbl(uint64_t u) {
    double d;
    std::memcpy(&d, &u, 8);
    return d;
}

// CMC_Integer::setValue 0x10068940 (RiKN 0x100684b0) zeroes its stack word, then tail-jumps into onChange:
// the flag is false whatever the value, so only ONBRUTALCHANGED is raised. the wine trace at IMOCOGNIA^CLAMP agrees
void Variable::writeInt(int x) {
    switch (v_.type) {
    case VType::Int: v_.i = x; break;
    case VType::Dbl: v_.d = bitsDbl((dblBits(v_.d) & 0xffffffff00000000ull) | (uint32_t)x); break;
    case VType::Bool:
        v_.b = (unsigned char)x;
        def_.b = (unsigned char)((uint32_t)x >> 8);
        boolPad_ = (uint16_t)((uint32_t)x >> 16);
        break;
    default:
        // the dword lands on the CXString's vtable pointer
        if (strictMode()) strictCrash("CMC_Integer::setValue 0x100684b0 on a STRING");
        v_ = convertTo(Value::ofInt(x));
        break;
    }
    onChange(false);
}

// fld quiets a signalling nan
static double fldBits(double x) {
    return std::isnan(x) ? bitsDbl(dblBits(x) | 0x0008000000000000ull) : x;
}

// CMC_Double::getValue (an fld of +0x50) on a parameter of any type: a variable gives its raw bytes (readDbl); a
// literal is read as its value, the temporary the dll reads is not carried
static double paramDbl(const Value& p) {
    if (auto* pv = dynamic_cast<Variable*>(p.var)) return pv->readDbl();
    return fldBits(p.convert(VType::Dbl).d);
}

// CMC_Double::swap. rikn 0x10053560 / rikwa 0x100539e0: the value FCOMP the first parameter's +0x50, TEST AH,0x44,
// JP: unequal or unordered keeps the first, equal takes the second (two operator==(name, "DBKGREST") with the result
// unused); fld / fstp of its +0x50; then onChange(new != old), a NaN changed. riwc 0x10067680, ric 0x10062490, riu
// 0x10048b20, risp 0x1002fa70: getValue of the first (0x10067840 / 0x1002fc10: fld [ecx+0x50]) FCOMP the value, TEST
// AH,0x40: equal or unordered takes the second; fld / fstp; then one onChange: 1 when old FCOMP new leaves C3 clear,
// else 0, so a NaN on either side is no change
void Variable::swapDbl(const Value& p1, const Value& p2, bool tail) {
    const double old = v_.d;
    const double x = paramDbl(p1);
    const bool c3 = engine::game().doubleC3Only;
    const bool same = c3 ? (x == old || x != x || old != old) : x == old;
    const double n = same ? paramDbl(p2) : x;
    v_.d = n;
    const bool changed = c3 ? (old != n && old == old && n == n) : old != n;
    onChange(changed, tail);
}

// CMC_Double::setValue rikn 0x10052f10 / rikwa 0x10053390: fld, fst (a signalling nan quieted), onChange(x != x).
// riwc 0x10067800, ric 0x100625d0, riu 0x10048c90, risp 0x1002fbd0: the parameter's two dwords moved as they are,
// then FCOMP of x with itself and TEST AH,0x40: equal and unordered both set C3, so always onChange(0)
void Variable::writeDbl(double x) {
    const bool c3 = engine::game().doubleC3Only;
    if (!c3) x = fldBits(x);
    uint64_t u = dblBits(x);
    switch (v_.type) {
    case VType::Dbl: v_.d = x; break;
    case VType::Int:
        v_.i = (int)(uint32_t)u;
        def_.i = (int)(uint32_t)(u >> 32);
        break;
    case VType::Bool:
        v_.b = (unsigned char)u;
        def_.b = (unsigned char)(u >> 8);
        boolPad_ = (uint16_t)(u >> 16);
        boolPast_ = (uint32_t)(u >> 32);
        break;
    default:
        if (strictMode()) strictCrash("CMC_Double::setValue 0x10052f10 on a STRING");
        v_ = convertTo(Value::ofDbl(x));
        break;
    }
    onChange(!c3 && std::isnan(x));
}

// a BOOL gives its whole dword: value, default and two padding bytes. a STRING's CXString is read
// as garbage by the dll; converted here
int Variable::readInt() const {
    if (v_.type == VType::Int) return v_.i;
    if (v_.type == VType::Dbl) return (int)(uint32_t)dblBits(v_.d);
    if (v_.type == VType::Bool) return (int)((uint32_t)v_.b | (uint32_t)def_.b << 8 | (uint32_t)boolPad_ << 16);
    return v_.toInt();
}

double Variable::readDbl() const {
    // getValue 0x10052f50 is an fld of whatever is at +0x50
    if (v_.type == VType::Dbl) return fldBits(v_.d);
    if (v_.type == VType::Int) return fldBits(bitsDbl((uint64_t)(uint32_t)v_.i | (uint64_t)(uint32_t)def_.i << 32));
    if (v_.type == VType::Bool) return fldBits(bitsDbl((uint64_t)(uint32_t)readInt() | (uint64_t)boolPast_ << 32));
    return v_.toDbl();
}

// CMC_String::setValue 0x1000759a compares the new value with its own copy: onChange(false)
static void writeStr(Variable* v, const std::string& s) {
    v->setRaw(Value::ofStr(s));
    v->onChange(false);
}

static void writeX(Variable* v, const script::XStr& x) {
    Value r = Value::ofStr(x.text);
    r.padLen = x.len - (int)x.text.size();
    r.xcap = x.cap;
    v->setRaw(r);
    v->onChange(false);
}

// a stored byte past the text is foreign unless strict mode stops first
static void foreignByte(const char* fn) {
    if (strictMode()) strictCrash(fn);
}

static float degToRadF(double deg) {
    float a = (float)deg;
    // fmul and fdiv at the precision in force (0x1009b99d, 0x1009b9a3)
    return (float)x87::fdiv(x87::fmul((double)a, 3.1415927410125732), 180.0);
}

// _ftol2 0x1015b1c0 takes the sse2 path: cvttsd2si, 0x80000000 outside the int range
static int dllFtol(double x) { return engine::game().crt->ftol(x); }

// CXString::IsUpper(int) 0x100fcdc0: A..Z and the cp1250 capitals
static bool isUpperCp1250(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return true;
    switch (c) {
    case 0xa5: case 0xc6: case 0xca: case 0xa3: case 0xd3: case 0xd1: case 0x8c: case 0xaf: case 0x8f: return true;
    default: return false;
    }
}

// the dll reads arguments past the parameter vector; strict mode stops there
static bool missing(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

// a parameter by its place, 0 / empty past the vector
static int argI(const script::Args& a, size_t i) { return i < a.size() ? a[i].toInt() : 0; }
static double argD(const script::Args& a, size_t i) { return i < a.size() ? a[i].toDbl() : 0.0; }
static std::string argS(const script::Args& a, size_t i) { return i < a.size() ? a[i].toStr() : std::string(); }

// CMC_Variable_Runner::run 0x10005dbc, table from prepareMthHashSet 0x100069e7
Value Variable::call(Ctx& ctx, const std::string& m, script::Args& a) {
    const bool tail = ctx.tail;
    ctx.tail = false;
    VType t = v_.type;
    if (auto own = engine::game().runnerOverrideColl) {
        if (Value r; own(*this, ctx, m, a, r)) return r;
    } else if (auto over = engine::game().runnerOverride) {
        if (Value r; over(*this, ctx, m, a, r)) return r;
    }

    // set 0x100071a8: argc > 0 and a parameter object
    if (m == "SET") {
        // one getParameter 0
        if (!a.empty()) {
            const Value p0 = a[0];
            if (!p0.isNull()) { [[clang::always_inline]] set(p0, tail); }
        }
        return {};
    }
    // get 0x100011b8: a copy; a BOOL hands back the object itself
    if (m == "GET") {
        if (t == VType::Str && !a.empty()) {
            int i = argI(a, 0);
            if (a.size() < 2) {
                // operator=(char) on s[i], no bounds check; '\0' at the end, one long, garbage past it
                std::string r;
                if (i >= 0 && i <= (int)v_.s.size()) r = std::string(1, i < (int)v_.s.size() ? v_.s[i] : '\0');
                else {
                    // the byte of the getValue copy (N 0x1009a8c0): past the NUL inside the block the heap's, taken
                    // as 0 (script::xInBlock); before the buffer or from +8 on the read leaves the block.
                    // operator=(char) 0x100fc740 makes it one long whatever the byte
                    if (!script::xInBlock(script::xOf(v_), i))
                        foreignByte("CMC_Variable_Runner::get 0x1009a8c0 (outside the block)");
                    r = std::string(1, '\0');
                }
                return Value::ofStr(r);
            }
            // GET(i, n): n == -1 means up to the end (+4)
            int n = argI(a, 1);
            const script::XStr h = script::xOf(v_);
            int end = n == -1 ? h.len : (int)((unsigned)i + (unsigned)n);
            const script::XStr x = script::xMid(h, i, end);
            // it goes on into a pooled CMC_String: the capacity is not followed
            Value r = Value::ofStr(x.text);
            r.padLen = x.len - (int)x.text.size();
            return r;
        }
        return v_;
    }
    // add 0x100019b0: set(calculate(arg, 1)), returns a copy of the sum
    if (m == "ADD") {
        if (missing(a, 1, "CMC_Variable_Runner::add 0x1009aba0")) return {};
        Value r = v_.calculate(a[0], OpAdd);
        set(r);
        return r;
    }
    // sub 0x10002e73: a STRING cuts (index, count) out, others set(calculate(arg, 2))
    if (m == "SUB") {
        if (t == VType::Str) {
            if (missing(a, 2, "CMC_Variable_Runner::sub 0x1009ac50")) return {};
            int i = argI(a, 0), n = argI(a, 1);
            // Right(i + n), Left(i), the sum through the local copy's operator=
            script::XStr w = script::xOf(v_);
            const script::XStr r = script::xRight(w, (int)((unsigned)i + (unsigned)n));
            script::xAssign(w, script::xConcat(script::xLeft(w, i), r));
            writeX(this, w);
            return {};
        }
        if (!missing(a, 1, "CMC_Variable_Runner::sub 0x1009ac50")) set(v_.calculate(a[0], OpSub));
        return {};
    }
    // mul 0x10002504 / div 0x10003a35 / mod 0x10004679: set(calculate(arg, 3/4/5)), null result
    if (m == "MUL" || m == "DIV" || m == "MOD") {
        if (missing(a, 1, "CMC_Variable_Runner::mul/div/mod")) return {};
        set(v_.calculate(a[0], m == "MUL" ? OpMul : m == "DIV" ? OpDiv : OpMod));
        return {};
    }
    // run cases 4 / 5 / 3: vcall inc / dec / clear, null result
    if (m == "INC") return inc(), Value{};
    if (m == "DEC") return dec(), Value{};
    if (m == "CLEAR") return clear(), Value{};
    // _switch 0x100057fe: vcall swap(param 0, param 1) without an argument check; int 0x10004be7,
    // double 0x1000274d and string 0x10004fd4 take the other of two values (string compared
    // case sensitively), bool 0x10005aab toggles and ignores them
    if (m == "SWITCH") {
        if (t == VType::Bool) return toggle(), Value{};
        if (missing(a, 2, "CMC_Variable_Runner::_switch 0x1009ab10")) return {};
        // the two slots as they are (args +0x14 [0] / [1], no getParameter: rikn 0x1009ab10, riwc 0x100b72b0, ric
        // 0x100aeb60), and swap reads their +0x50: an expression's is its result pointer, not a value. under the
        // guards an expression is calculated once, as the port did before
        const Value& s0 = a.slot(0);
        const Value& s1 = a.slot(1);
        if ((s0.lazy || s1.lazy) && strictMode())
            strictCrash("CMC_Variable_Runner::_switch 0x1009ab10 (swap reads +0x50 of a CMC_Expression)");
        const Value p0 = script::calculatedOnce(s0), p1 = script::calculatedOnce(s1);
        if (t == VType::Dbl) return swapDbl(p0, p1), Value{};
        Value x = p0.convert(t), y = p1.convert(t);
        bool same = t == VType::Str ? v_.s == x.s : v_.equals(x);
        set(same ? y : x);
        return {};
    }
    // run case 8: vcall resetINI; setDefault 0x10006b90: vcall setDefault(param 0)
    if (m == "RESETINI") return resetIni(), Value{};
    if (m == "SETDEFAULT") {
        if (!missing(a, 1, "CMC_Variable_Runner::setDefault 0x1009aee0")) setDefault(a[0]);
        return {};
    }
    // abs 0x10001938: |param 0| through CMC_Integer::setValue on the object, whatever its type
    if (m == "ABS") {
        if (missing(a, 1, "CMC_Variable_Runner::abs 0x1009af10")) return {};
        int x = argI(a, 0);
        int r = x < 0 ? (int)(0u - (unsigned)x) : x;
        writeInt(r);
        return Value::ofInt(r);
    }
    // and 0x1000354e / or 0x10003292 / xor 0x10001055: the object read and written as an integer
    if (m == "AND" || m == "OR" || m == "XOR") {
        if (missing(a, 1, "CMC_Variable_Runner::and/or/xor")) return {};
        unsigned x = (unsigned)argI(a, 0), y = (unsigned)readInt();
        unsigned r = m == "AND" ? (x & y) : m == "OR" ? (x | y) : (x ^ y);
        writeInt((int)r);
        return Value::ofInt((int)r);
    }
    // not 0x10001faa: a STRING reverses, anything else is ~ as an integer
    if (m == "NOT") {
        if (t == VType::Str) {
            // from +4 - 1 down (N 0x1009b050): past the text the getValue copy's bytes, the heap's, taken as 0
            // (script::xReverse); +4 is inside the block, the dll goes on
            if (v_.padLen > 0) {
                const script::XStr r = script::xReverse(script::xOf(v_));
                writeX(this, r);
                Value out = Value::ofStr(r.text);
                out.padLen = r.len - (int)r.text.size();
                return out;
            }
            std::string t = v_.s.c_str();
            std::string r(t.rbegin(), t.rend());
            writeStr(this, r);
            return Value::ofStr(r);
        }
        int r = ~readInt();
        writeInt(r);
        return Value::ofInt(r);
    }
    // clamp 0x1000769e: INTEGER and DOUBLE only
    if (m == "CLAMP") {
        if (t != VType::Int && t != VType::Dbl) return {};
        if (missing(a, 2, "CMC_Variable_Runner::clamp 0x1009b4a0")) return {};
        if (t == VType::Int) {
            int lo = argI(a, 0), hi = argI(a, 1), x = v_.i;
            if (x < lo) x = lo;
            else if (hi < x) x = hi;
            writeInt(x);
            return Value::ofInt(x);
        }
        double lo = argD(a, 0), hi = argD(a, 1), x = v_.d;
        if (x < lo) x = lo;
        else if (hi < x) x = hi;
        writeDbl(x);
        return Value::ofDbl(x);
    }
    return callLater(ctx, m, a, tail, t);
}

Value Variable::callLater(Ctx& ctx, const std::string& m, script::Args& a, bool tail, VType t) {
    // sqrt 0x100035c6: the object as a CMC_Double in and out, args ignored
    if (m == "SQRT") {
        // _CIsqrt 0x1015b43c
        double r = msvcr80::sqrtEntry(readDbl(), x87::nowCw());
        writeDbl(r);
        return Value::ofDbl(r);
    }
    // sind 0x10005ed9 / cosd 0x1000247d: float degrees, float pi, float result
    if (m == "SINUS" || m == "COSINUS") {
        if (missing(a, 1, "CMC_Variable_Runner::sind/cosd")) return {};
        float rad = degToRadF(argD(a, 0));
        // _CIsin / _CIcos of the imported msvcr80 (0x1015b278, 0x1015b272), both dlls
        const x87::DD v = m == "SINUS" ? msvcr80::sinEntry((double)rad, x87::nowMxcsr(), x87::nowCw())
                                       : msvcr80::cosEntry((double)rad, x87::nowMxcsr(), x87::nowCw());
        float r = x87::toFloat(v);
        writeDbl((double)r);
        return Value::ofDbl((double)r);
    }
    // arcTan 0x100068b1: atan(param 0) * 180.0 / 3.141592654 (the dll's pi constant 0x1019ba90)
    if (m == "ARCTAN") {
        if (missing(a, 1, "CMC_Variable_Runner::arcTan 0x1009b7d0")) return {};
        // _CIatan of the imported msvcr80 (0x1015b448), then fmul 180 and fdiv pi at the precision in force
        const unsigned cw = x87::nowCw();
        // getParameterDouble 0 once (rikn 0x1009b7ec, riwc 0x100b7dfa, ric 0x100af68a)
        const double arg = argD(a, 0);
        x87::DD d = msvcr80::atanEntry(arg, x87::nowMxcsr(), cw);
        const bool zero = d.h == 0.0;  // 0 * 180 / pi keeps the zero's sign, the sums would not
        d = x87::atPrecision(x87::mul(d, {180.0, 0.0}), cw);
        d = x87::atPrecision(x87::div(d, {3.141592654, 0.0}), cw);
        double r = zero ? msvcr80::atanEntry(arg, x87::nowMxcsr(), cw).h : d.h + d.l;
        writeDbl(r);
        return Value::ofDbl(r);
    }
    // arcTanEX 0x10003ef4: atan2(param 0, param 1) in degrees, 360 added below 0; a third
    // argument gives _ftol(angle + it) % 360. the object and the result get the same value
    if (m == "ARCTANEX") {
        if (missing(a, 2, "CMC_Variable_Runner::arcTanEX 0x1009b850")) return {};
        // _CIatan2 leaves 64 bits (0x78183a6a, fpatan); the fmul 180, the fdiv pi and the fadd 360 round to the precision
        // in force, 53 bits or, under a newton step, 24: BFITMP105 runs this from ANNRAKIETA's ONSIGNAL^TRANSFORM
        const double ay = argD(a, 0), ax = argD(a, 1);
        const unsigned cw = x87::inStep ? x87::kStepCw : 0x27fu;
        x87::DD r = msvcr80::atan2Entry(ay, ax);
        const double zero = r.h;
        r = x87::atPrecision(x87::mul(r, {180.0, 0.0}), cw);
        r = x87::atPrecision(x87::div(r, {3.141592654, 0.0}), cw);
        if (r.h < 0) r = x87::atPrecision(x87::add(r, {360.0, 0.0}), cw);
        // a zero from the handler keeps its sign through the fmul and the fdiv; a nan the sums keep
        double out = zero == 0.0 ? zero : r.h + r.l;
        if (a.size() == 3) out = (double)(dllFtol(x87::fadd(argD(a, 2), out)) % 360);
        writeDbl(out);
        return Value::ofDbl(out);
    }
    // power 0x10004ff7: INTEGER by repeated squaring (1 / x for a negative exponent) and _ftol,
    // DOUBLE through float pow on float inputs; other types null
    if (m == "POWER") {
        if (t != VType::Int && t != VType::Dbl) return {};
        if (missing(a, 1, "CMC_Variable_Runner::power 0x1009e120")) return {};
        if (t == VType::Int) {
            int e = argI(a, 0);
            unsigned n = e < 0 ? 0u - (unsigned)e : (unsigned)e;
            double base = (double)v_.i, res = 1.0;
            for (;;) {
                if (n & 1) res = x87::fmul(res, base);  // 0x1009e17a
                n >>= 1;
                if (!n) break;
                base = x87::fmul(base, base);  // 0x1009e182
            }
            if (e < 0) res = x87::fdiv(1.0, res);  // 0x1009e18c
            int r = dllFtol(res);
            writeInt(r);
            return Value::ofInt(r);
        }
        // 0x1009e1d4 to 0x1009e1fd: st1 the object as a float, st0 the argument as a float, _CIpow through the
        // thunk 0x1015b436, fstp to a float
        const double x = (double)(float)v_.d, y = (double)(float)argD(a, 0);
        float r = x87::toFloat(engine::game().crt->ciPow(x, y, x87::nowMxcsr(), x87::nowCw()));
        writeDbl((double)r);
        return Value::ofDbl((double)r);
    }
    // log 0x10001feb: DOUBLE only, float log of the float argument
    if (m == "LOG") {
        if (t != VType::Dbl) return {};
        if (missing(a, 1, "CMC_Variable_Runner::log 0x1009b240")) return {};
        // 0x1009b27b to 0x1009b28d: the argument as a float, _CIlog through the thunk 0x1015b430, fstp to a float
        float r = x87::toFloat(
            engine::game().crt->ciLog((double)(float)argD(a, 0), x87::nowMxcsr(), x87::nowCw()));
        writeDbl((double)r);
        return Value::ofDbl((double)r);
    }
    // sgn 0x1000317f: the object as a double, compared as a float
    if (m == "SGN") {
        float d = (float)readDbl();
        return Value::ofInt(d > 0.0f ? 1 : d < 0.0f ? -1 : 0);
    }
    // round 0x100074e6, body 0x1009c590: DOUBLE only, _ftol(x * 100) % 100 >= 50 gives _ftol(x) + 1, else _ftol(x)
    if (m == "ROUND") {
        if (t != VType::Dbl) return {};
        const int i = dllFtol(v_.d);
        const int h = dllFtol(x87::fmul(v_.d, 100.0));
        return Value::ofInt(h % 100 >= 50 ? (int)((unsigned)i + 1u) : i);
    }
    // maxa 0x1000583a / mina 0x10005b14: doubles, written back as a double
    if (m == "MAXA" || m == "MINA") {
        if (missing(a, 1, "CMC_Variable_Runner::maxa/mina")) return {};
        double r = argD(a, 0);
        for (size_t i = 1; i < a.size(); i++) {
            double d = argD(a, i);
            if (m == "MAXA" ? (r < d) : (d < r)) r = d;
        }
        writeDbl(r);
        return Value::ofDbl(r);
    }
    // length 0x10006cc1: INTEGER / DOUBLE: float(float(y*y) + float(x*x)) then float sqrt,
    // written back as a double; STRING: its length; others null
    if (m == "LENGTH") {
        if (t == VType::Dbl || t == VType::Int) {
            if (missing(a, 2, "CMC_Variable_Runner::length 0x1009b620")) return {};
            double x = argD(a, 0), y = argD(a, 1);
            // fmul and fadd at the precision in force (0x1009b6f3, 0x1009b715, 0x1009b721)
            float yy = (float)x87::fmul(y, y), xx = (float)x87::fmul(x, x);
            float s = (float)x87::fadd((double)xx, (double)yy);
            float r = (float)msvcr80::sqrtEntry((double)s, x87::nowCw());
            writeDbl((double)r);
            return Value::ofDbl((double)r);
        }
        if (t == VType::Str) return Value::ofInt((int)v_.s.size() + v_.padLen);
        return {};
    }
    // upper 0x10005bbe / lower 0x100057f9: vcall upper 0x10004c2d / lower 0x100059ca, onChange(true)
    if (m == "UPPER" || m == "LOWER") {
        if (t == VType::Str) {
            v_.s = m == "UPPER" ? upper(v_.s) : lower(v_.s);
            onChange(true);
        }
        return {};
    }
    // find 0x10002b21: STRING only, FindSubString(sub, start)
    if (m == "FIND") {
        if (t != VType::Str) return {};
        if (missing(a, 1, "CMC_Variable_Runner::find 0x1009bcb0")) return {};
        const std::string sub = argS(a, 0).c_str(), text = v_.s.c_str();
        int from = a.size() > 1 ? argI(a, 1) : 0;
        if (from < 0 || from > (int)text.size()) {
            // strstr 0x78144b90 with an empty needle returns its start without reading it
            if (sub.empty()) return Value::ofInt(from);
            // the hay is the getValue copy (N 0x1009bcb0): inside the block past the NUL the heap's bytes, taken
            // as 0 (script::xInBlock), so no match; before the buffer or from +8 on the read leaves the block
            if (!script::xInBlock(script::xOf(v_), from))
                foreignByte("CXString::FindSubString 0x100fdb40 (outside the block)");
            return Value::ofInt(-1);
        }
        size_t hit = text.find(sub, (size_t)from);
        return Value::ofInt(hit == std::string::npos ? -1 : (int)hit);
    }
    // cut 0x10005c95
    if (m == "CUT") {
        if (t != VType::Str) return {};
        if (missing(a, 2, "CMC_Variable_Runner::cut 0x1009bde0")) return {};
        int start = argI(a, 0);
        const int n = argI(a, 1);
        const script::XStr h = script::xOf(v_);
        int end = (int)((unsigned)n + (unsigned)start);
        if (n <= 0 || end > h.len) end = h.len;
        writeX(this, script::xMid(h, start, end));
        return {};
    }
    // replaceAt 0x10004d68
    if (m == "REPLACEAT") {
        if (t != VType::Str) return {};
        if (missing(a, 2, "CMC_Variable_Runner::replaceAt 0x1009bf70")) return {};
        int i = argI(a, 0);
        const script::XStr h = script::xOf(v_);
        if (i > h.len) return {};
        const script::XStr ins = script::xOf(a[1].convert(VType::Str));
        int after = (int)((unsigned)i + (unsigned)ins.len);
        const script::XStr tail = after > h.len ? script::xOf(std::string()) : script::xRight(h, after);
        writeX(this, script::xConcat(script::xConcat(script::xLeft(h, i), ins), tail));
        return {};
    }
    // insertAt 0x10003e81: (index, text[, times])
    if (m == "INSERTAT") {
        if (t != VType::Str) return {};
        if (missing(a, 2, "CMC_Variable_Runner::insertAt 0x1009c1d0")) return {};
        int i = argI(a, 0);
        const script::XStr ins = script::xOf(a[1].convert(VType::Str));
        int n = a.size() < 3 ? 1 : argI(a, 2);
        // the copy made once and assigned from the value after each round
        script::XStr w = script::xOf(v_);
        for (int k = 0; k < n; k++) {
            const script::XStr r = script::xRight(w, i);
            writeX(this, script::xConcat(script::xConcat(script::xLeft(w, i), ins), r));
            script::xAssign(w, script::xOf(v_));
        }
        return {};
    }
    // replace 0x10004787: CXString::replace(from, to) on every match
    if (m == "REPLACE") {
        if (t != VType::Str) return {};
        if (missing(a, 2, "CMC_Variable_Runner::replace 0x1009c430")) return {};
        const script::XStr from = script::xOf(a[0].convert(VType::Str)), to = script::xOf(a[1].convert(VType::Str));
        writeX(this, script::xReplace(script::xOf(v_), from, to));
        return {};
    }
    // isUpperLetter 0x10004831: a BOOL, FALSE for anything but a STRING
    if (m == "ISUPPERLETTER") {
        if (t != VType::Str) return Value::ofBool(false);
        if (missing(a, 1, "CMC_Variable_Runner::isUpperLetter 0x1009c640")) return Value::ofBool(false);
        int i = argI(a, 0);
        // s[i] of the getValue copy (N 0x1009c640) unchecked: '\0' at the end, past it inside the block the heap's
        // bytes, taken as 0 (script::xInBlock): false. before the buffer or from +8 on the read leaves the block
        if (!script::xInBlock(script::xOf(v_), i)) foreignByte("CXString::IsUpper 0x100fcdc0 (outside the block)");
        unsigned char c = (i >= 0 && i < (int)v_.s.size()) ? (unsigned char)v_.s[i] : 0;
        return Value::ofBool(isUpperCp1250(c));
    }
    // copyFile 0x10002f04: CopyFileA(src, dst, FALSE) on resolveFileNameEx paths, bool result,
    // the variable itself untouched
    if (m == "COPYFILE") {
        if (missing(a, 2, "CMC_Variable_Runner::copyFile 0x1009def0")) return Value::ofBool(false);
        // W 0x1009e610: resolveFileNameEx first, then a leading "~" of the result is cut and the
        // rest is CopyFileA's name as it is (relative to the current folder): no CFile::Open
        // getLocalPath for it
        auto name = [&](const std::string& n) {
            if (engine::game().fileTilde && !n.empty() && n[0] == '~' && n.find('?') == std::string::npos)
                return platform::Vfs::normalize(n.substr(1));
            return engine::resolveFileEx(n, "");
        };
        std::string src = name(argS(a, 0)), dst = name(argS(a, 1));
        // N 0x1009def0: a destination folder that is not there fails; W 0x1009e610 makes it first
        // (MakeSureDirectoryPathExists on the destination, 0x1009e793)
        auto data = platform::vfs().readPlain(src);
        bool ok = data && platform::vfs().writePlain(dst, *data, engine::game().copyFileMakesDirs);
        return Value::ofBool(ok);
    }
    // random 0x10005420 (body 0x1009b3d0): srand(time(0)) first, then CXRandom::random(n) or
    // (min, n); an INTEGER takes the value
    if (m == "RANDOM") {
        engine::srandTime();
        int r = 0;
        if (a.size() == 1) r = engine::random(argI(a, 0));
        else if (a.size() >= 2) {
            // getParameterInteger 0, then 1 (rikn 0x1009b401 / 0x1009b40f, riwc 0x100b7ade / 0x100b7aea, ric
            // 0x100af36e / 0x100af37a)
            const int lo = argI(a, 0);
            const int n = argI(a, 1);
            r = engine::random(lo, n);
        }
        if (t == VType::Int) writeInt(r);
        return Value::ofInt(r);
    }
    return Object::call(ctx, m, a);
}

std::unique_ptr<Variable> makeVariable(Container* c, const std::string& name, VType t, const CnvElement* e) {
    auto v = std::make_unique<Variable>(c, name, t);
    if (e) {
        v->def = e;
        Value val;
        switch (t) {
        case VType::Int: val = Value::ofInt(e->getInt("VALUE")); break;
        case VType::Str: val = Value::ofStr(e->get("VALUE")); break;
        case VType::Bool: val = Value::ofBool(e->getBool("VALUE")); break;
        case VType::Dbl: val = Value::ofDbl(e->getDouble("VALUE")); break;
        default: break;
        }
        v->setRaw(val);
        Value def = val;
        if (e->get("DEFAULT") != "") {
            switch (t) {
            case VType::Int: def = Value::ofInt(e->getInt("DEFAULT")); break;
            case VType::Str: def = Value::ofStr(e->get("DEFAULT")); break;
            case VType::Bool: def = Value::ofBool(e->getBool("DEFAULT")); break;
            case VType::Dbl: def = Value::ofDbl(e->getDouble("DEFAULT")); break;
            default: break;
            }
        }
        v->setDefault(def);
        // CMC_Variable ctor 0x1000733d (N 0x10099fb0): +0x4c TOINI, +0x4d TOINI or NETNOTIFY; ric's 0x100adda0:
        // NETNOTIFY alone
        v->toIni = e->getBool("TOINI");
        v->netNotify = engine::game().varNetNotifyOnly ? e->getBool("NETNOTIFY") : v->toIni || e->getBool("NETNOTIFY");
    }
    return v;
}

// ---- net and serialize (Difference 9) ----

int Variable::bufferLen() const {
    switch (v_.type) {
    case VType::Int: return 8;
    case VType::Bool: return 5;
    case VType::Dbl: return 0xc;
    case VType::Str: return (int)v_.s.size() + v_.padLen + 5;
    default: return 0;
    }
}

static void le32(std::string& s, size_t at, uint32_t v) {
    for (int i = 0; i < 4; i++) s[at + i] = (char)((v >> (8 * i)) & 0xff);
}

std::string Variable::netstoreOf(const Value& v) {
    std::string s;
    switch (v.type) {
    case VType::Int:
        s.assign(8, '\0');
        le32(s, 0, 1);
        le32(s, 4, (uint32_t)v.i);
        break;
    case VType::Bool:
        s.assign(5, '\0');
        le32(s, 0, 3);
        s[4] = (char)(v.b == 1 ? 1 : 0);
        break;
    case VType::Dbl:
        s.assign(0xc, '\0');
        le32(s, 0, 4);
        std::memcpy(&s[4], &v.d, 8);
        break;
    case VType::Str:
        s.assign(v.s.size() + (size_t)v.padLen + 5, '\0');
        le32(s, 0, 2);
        std::memcpy(&s[4], v.s.c_str(), v.s.size() + 1);
        break;
    default:
        break;
    }
    return s;
}

std::string Variable::netstore() const { return netstoreOf(v_); }

void Variable::netrestore(const std::string& buf, size_t off) {
    const size_t p = off + 4;
    Value r = v_;
    switch (v_.type) {
    case VType::Int: {
        uint32_t u = 0;
        for (int i = 0; i < 4 && p + i < buf.size(); i++) u |= (uint32_t)(uint8_t)buf[p + i] << (8 * i);
        r.i = (int)u;
        break;
    }
    case VType::Bool: r.b = p < buf.size() && buf[p] == 1 ? 1 : 0; break;
    case VType::Dbl:
        if (p + 8 <= buf.size()) std::memcpy(&r.d, buf.data() + p, 8);
        break;
    case VType::Str: {
        // operator=(char*) of p: up to the NUL
        const size_t e = p < buf.size() ? buf.find('\0', p) : std::string::npos;
        r = Value::ofStr(p < buf.size() ? buf.substr(p, e == std::string::npos ? std::string::npos : e - p) : "");
        break;
    }
    default: break;
    }
    if (v_.type == VType::Str) take(r);
    else v_ = r;
}

bool netrestoreValue(const std::string& buf, size_t off, Value& out) {
    uint32_t t = 0;
    for (int i = 0; i < 4 && off + i < buf.size(); i++) t |= (uint32_t)(uint8_t)buf[off + i] << (8 * i);
    VType vt;
    switch (t) {
    case 1: vt = VType::Int; break;
    case 2: vt = VType::Str; break;
    case 3: vt = VType::Bool; break;
    case 4: vt = VType::Dbl; break;
    default:
        if (strictMode()) strictCrash("CMC_VariableFactory::netrestore 0x1009f080 (vt 0xdc on null)");
        return false;
    }
    Variable tmp(nullptr, "temp", vt);
    tmp.netrestore(buf, off);
    out = tmp.value();
    return true;
}

void Variable::onNetChange(const Value& v) {
    const bool keep = netNotify;
    if (signalFlag("ONNETCHANGE")) onSignal("ONNETCHANGE");
    netNotify = false;
    set(v);
    netNotify = keep;
}

void Variable::serialize(XArchive& ar) {
    uint8_t ini = toIni ? 1 : 0, nn = netNotify ? 1 : 0;
    if (ar.storing) {
        ar.putBool(ini);
        ar.putBool(nn);
    } else {
        ar.getBool(ini);
        ar.getBool(nn);
        toIni = ini != 0;
        netNotify = nn != 0;
    }
    // CXArchive << double 0x100f0600: fmul by 10000.0, _ftol2; >> double 0x100f03b0: an i32, fild,
    // fdiv by 10000.0 (riwc's own: archiveDoubleOut / In)
    auto putD = [&](double d) { ar.putInt(archiveDoubleOut(d)); };
    auto getD = [&](double& d) {
        int32_t i = 0;
        ar.getInt(i);
        d = archiveDoubleIn(i);
    };
    // operator<<(CXString) of a CXString(const&) copy: +4 and that many bytes, past a padded
    // text its NUL and then the copy's own block (strict stops, 0 here)
    auto putS = [&](const Value& s) {
        const int pad = s.padLen;
        std::string b = s.s;
        if (pad > 0) {
            b += '\0';
            if (pad > 1 && strictMode()) strictCrash("CMC_String::serialize 0x10090060 (heap bytes after a padded text)");
            b.append((size_t)pad - 1, '\0');
        }
        ar.putString(b);
    };
    switch (v_.type) {
    case VType::Int:
        if (ar.storing) {
            ar.putInt(v_.i);
            ar.putInt(def_.i);
        } else {
            ar.getInt(v_.i);
            ar.getInt(def_.i);
        }
        break;
    case VType::Bool:
        if (ar.storing) {
            ar.putBool(v_.b);
            ar.putBool(def_.b);
        } else {
            // >> int into +0x50 (+0x50..+0x53), then >> int into +0x51 (+0x51..+0x54): the last
            // byte lands past the 0x54 byte object
            int32_t a = (int32_t)((uint32_t)v_.b | (uint32_t)def_.b << 8 | (uint32_t)boolPad_ << 16);
            ar.getInt(a);
            v_.b = (uint8_t)a;
            int32_t c = (int32_t)((uint32_t)(uint8_t)(a >> 8) | (uint32_t)(uint16_t)(a >> 16) << 8 |
                                  (uint32_t)(boolPast_ & 0xff) << 24);
            ar.getInt(c);
            def_.b = (uint8_t)c;
            boolPad_ = (uint16_t)((uint32_t)c >> 8);
            boolPast_ = (boolPast_ & ~0xffu) | ((uint32_t)c >> 24);
        }
        break;
    case VType::Dbl:
        if (ar.storing) {
            putD(v_.d);
            putD(def_.d);
        } else {
            getD(v_.d);
            getD(def_.d);
        }
        break;
    case VType::Str:
        if (ar.storing) {
            putS(v_);
            putS(def_);
        } else {
            std::string a, b;
            ar.getString(a);
            ar.getString(b);
            take(Value::ofStr(a));
            def_ = Value::ofStr(b);
        }
        break;
    default:
        break;
    }
}

}
