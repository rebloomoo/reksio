#include "objects/object.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <unordered_map>

#include "engine/game.h"
#include "engine/msgbox.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "script/interp_risp.h"
#include "objects/gfxref.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

namespace bloomoo::objects {

// CMC_Object::typeToString 0x100039c2: two jump tables (types 1..0x67, 0x7d1..0x7de) plus
// compares; every case assigns its literal and returns, except FILTER (below)
std::string typeToString(int type) {
    switch (type) {
    case 1000: return "APPLICATION";
    case 1: return "INTEGER";
    case 2: return "STRING";
    case 3: return "BOOL";
    case 4: return "DOUBLE";
    case 10: return "CONDITION";
    case 0xb: return "COMPLEX CONDITION";
    case 0xc: return "EXPRESSION";
    case 0xd: return "BEHAVIOUR";
    case 100: return "MOUSE";
    case 0x65: return "KEYBOARD";
    case 0x66: return "RANDOM";
    case 0x67: return "CANVAS OBSERVER";
    case 2000: return "ANIMO";
    case 0x3e9: return "EPISODE";
    case 0x3ea: return "SCENE";
    case 0xbb9: return "ARRAY";
    case 0x7d1: return "BUTTON";
    case 0x7d2: return "FONT";
    case 0x7d4: return "SEQUENCE";
    case 0x7d5: return "SOUND";
    case 0x7d6: return "TEXT";
    case 0x7d7: return "TIMER";
    case 0x7d8: return "IMAGE";
    case 0x7da: return "NETPEER";
    case 0x7dd: return "DIALOG";
    // default 0x10075dc7: CXString::toString(type) 0x100066ae assigned to the result, so a type
    // without a case is its decimal number (EDITBOX 0x7d9 "2009"); FILTER 0x7de's case at
    // 0x10075dbb assigns "FILTER" and falls through into it, so it is "2014" too
    default: return std::to_string(type);
    }
}

// the objects alive now, by address, with their uid (an address can be reused). never freed, so
// objects destroyed at exit still find it
static std::unordered_map<const Object*, uint64_t>& liveObjects() {
    static auto* m = new std::unordered_map<const Object*, uint64_t>();
    return *m;
}
static uint64_t gUid = 0;

uint64_t Object::lastUid() { return gUid; }
size_t Object::liveCount() { return liveObjects().size(); }

bool Object::alive(const Object* o, uint64_t uid) {
    auto it = liveObjects().find(o);
    return it != liveObjects().end() && it->second == uid;
}

Object::Object(Container* c, std::string name, int type) : uid_(++gUid), name_(std::move(name)), type_(type), container_(c) {
    liveObjects()[this] = uid_;
}

// CMC_Object::~CMC_Object 0x10078f40 raises ONDONE again (flag set) before flushBehList, through
// CMC_Object's own onSignal; by then unload has deleted what came before in the vector, the
// handler behaviour too as a rule (freed memory in the dll): skipped unless strict
Object::~Object() {
    liveObjects().erase(this);
    if (signalFlag("ONDONE") && hasHandler("ONDONE") && strictMode())
        strictCrash("CMC_Object::~CMC_Object 0x10078f40 (ONDONE after its handler may be gone)");
}

void Object::done() {
    // risp's CMC_Object::done 0x10036f00: onSignal("onDone"), no flag
    if (engine::game().sceneSignalsUnflagged || signalFlag("ONDONE")) onSignal("ONDONE");
}

static uint32_t gSerial = 0;

void Object::addHandler(const std::string& signal, Behaviour* beh, std::vector<std::string> params, Container* owner,
                        int hasParams, Object* obj) {
    bool withArray = hasParams < 0 ? !params.empty() : hasParams != 0;
    if (!obj) obj = beh;
    if (auto* bp = engine::game().behaviourPairs)
        return bp->add(*this, signal, beh, std::move(params), owner ? owner : container_, withArray, obj);
    // verifyBehaviour 0x100072b6 always passes; with +0x26 set removeBehaviourForce goes first,
    // which empties the list and keeps it (0x10077c70)
    if (overrideSignals) {
        auto it = handlers_.find(signal);
        if (it != handlers_.end()) it->second.clear();
    }
    // getSignalIndex 0x10001546 (body 0x100786e0): the name before '^' compared with each name of
    // getBehavioursList, -1 for none and for a list removeAllBehaviours dropped. addBehaviour
    // 0x100790e0 writes flags[index] = 1 without a check: -1 is the byte before the array
    int idx = -1;
    std::string base = signal.substr(0, signal.find('^'));
    if (!noSignalList_) {
        auto names = signalNames();
        for (size_t i = 0; i < names.size() && idx < 0; i++)
            if (names[i] == base) idx = (int)i;
    }
    if (idx >= 0) flags_.insert(base);
    else if (strictMode()) strictCrash("CMC_Object::addBehaviour 0x100790e0 (flags[-1] written)");
    // the table made on the first add (CHashtable(0x65, 0.75), 0x1007918c), a new key put
    if (!handlerKeys_.exists()) handlerKeys_.create(0x65, 0.75);
    if (!handlers_.count(signal)) keyPut(signal);
    handlers_[signal].push_back({beh, obj, std::move(params), owner ? owner : container_, ++gSerial, beh ? beh->name() : "", withArray,
                                 obj ? obj->uid() : 0});
}

void Object::removeHandlers(const std::string& signal) {
    if (handlers_.erase(signal)) keyRemove(signal);
}

bool factoryRunner(int t) {
    // riwc's getRunner 0x1009a630 has no 0x7ea (GRBUFFER) and no 0x7eb (INTERNET) case
    if ((t == 0x7ea || t == 0x7eb) && engine::game().noGrBufferInternet) return false;
    // ric's getRunner 0x100926a0 has no 0x7e7 (JOYSTICK) and no 0x7e8 (MOVIE) case either
    if ((t == 0x7e7 || t == 0x7e8) && engine::game().factoryNoJoystickMovie) return false;
    switch (t) {
    case 0: case 1: case 2: case 3: case 4: case 0xc: case 10: case 0xb: case 0xd:
    case 100: case 0x65: case 0x66: case 0x67: case 1000: case 0x3e9: case 0x3ea: case 2000:
    case 3000: case 0x7d1: case 0x7d2: case 0x7d4: case 0x7d5: case 0x7d6: case 0x7d7: case 0x7d8:
    case 0x7d9: case 0x7db: case 0x7dc: case 0x7dd: case 0x7de: case 0x7df: case 0x7e0: case 0x7e1:
    case 0x7e2: case 0x7e3: case 0x7e4: case 0x7e5: case 0x7e6: case 0x7e7: case 0x7e8: case 0x7ea:
    case 0x7eb: case 11000: case 0xbb9: case 0xbba: case 0xbbb: case 0xbbc: case 0xbbd: case 0xbbe:
    case 12000:
        return true;
    default:
        return false;
    }
}

void Object::serializeBase(XArchive& ar) {
    if (ar.storing) {
        std::vector<std::string> keys;
        if (handlerKeys_.exists()) keys = handlerKeys_.keys();
        ar.putString(name_);
        ar.putInt((int32_t)keys.size());
        if (keys.empty()) return;
        // the first key, then getName 0x1000137f on the CXVector's +0x10 (0x3f400000)
        ar.putString(keys[0]);
        if (strictMode()) strictCrash("CMC_Object::serialize 0x100788b0 (a CXVector read as a CXPair)");
        return;
    }
    ar.getString(name_);
    int32_t n = 0;
    ar.getInt(n);
    if (n > 0) {
        // the old table is leaked, not freed: nothing it held is found again
        handlers_.clear();
        handlerKeys_.create(0x65, 0.75);
        serialPairs_.clear();
    }
    for (int32_t i = 0; i < n; i++) {
        SerialPair p;
        ar.getString(p.key);
        ar.getString(p.behName);
        int32_t k = 0;
        ar.getInt(k);
        p.hasParams = k > 0;
        for (int32_t j = 0; j < k; j++) {
            std::string v;
            ar.getString(v);
            p.params.push_back(std::move(v));
        }
        handlerKeys_.put(p.key);
        serialPairs_.push_back(std::move(p));
    }
}

void Object::keyPut(const std::string& signal) { handlerKeys_.put(signal); }
void Object::keyRemove(const std::string& signal) { handlerKeys_.remove(signal); }

void Object::onSceneDone(Container* scene) {
    for (auto it = handlers_.begin(); it != handlers_.end();) {
        auto& v = it->second;
        bool had = !v.empty();
        for (size_t i = 0; i < v.size();)
            if (v[i].owner == scene) v.erase(v.begin() + (long)i);
            else i++;
        // only a list that just lost its last entry is removed (size checked after a removal)
        if (had && v.empty()) {
            keyRemove(it->first);
            it = handlers_.erase(it);
        }
        else ++it;
    }
}

bool Object::hasHandler(const std::string& signal) const {
    auto it = handlers_.find(signal);
    return it != handlers_.end() && !it->second.empty();
}

// CMC_Object::initializeBehaviours 0x100019ce: each property against each name of the list
// (startsWith, no break); "{...}" makes beh_[CLASS_]NAME_PROP in the container, else NAME(params)
// is found there (params by toVector ", \n\r"); a found one goes through addBehaviour and the
// matched name's flag is set. addBehaviour (vtable 0x6c) gets the defining container as the
// owner (ebx at 0x10077888), so onSceneDone drops what a scene attached
void Object::initHandlers(Container* defContainer, const script::CnvElement* e) {
    // the old +0x30 list goes and a new empty one is made (its behaviours are not deleted); a
    // name list dropped by removeAllBehaviours is fetched again (vtable 0x60)
    tmpBehs_.clear();
    noSignalList_ = false;
    // riwc's initializeBehaviours 0x1008c6d0: the list fetched again (vt 0x5c) and, when there is one, a new
    // flag array of its size, cleared (rikn / rikwa make it once and keep it)
    if (engine::game().behaviourPairs && !signalNames().empty()) flags_.clear();
    if (!e) {
        // no element: every entry's behaviour is found again by its name in the container and,
        // when the signal is in the list (getBehaviourIndex 0x10003fad, startsWith), replaces
        // it and sets the flag. the dll deletes the replaced object and reads the name of a null
        // entry; neither here
        if (!defContainer) return;
        auto names = signalNames();
        for (auto& [sig, list] : handlers_)
            for (auto& h : list) {
                if (h.behName.empty()) continue;
                int idx = -1;
                for (size_t i = 0; i < names.size() && idx < 0; i++)
                    if (script::startsWith(sig, names[i])) idx = (int)i;
                auto* b = dynamic_cast<Behaviour*>(defContainer->getObject(h.behName));
                if (idx != -1 && b) {
                    h.beh = b;
                    h.obj = b;
                    h.objUid = b->uid();
                    if (!noSignalList_) flags_.insert(names[idx]);
                }
            }
        return;
    }
    auto names = signalNames();
    for (auto& p : e->props) {
        for (auto& sig : names) {
            if (!script::startsWith(p.name, sig)) continue;
            if (!defContainer || p.value.empty()) continue;
            std::string v = script::allTrim(p.value);
            if (!v.empty() && v[0] == '{') {
                std::string bname = "beh_";
                // riwc 0x1008c6d0: "beh_" + name + "_" + property, no CLASS prefix
                if (defContainer->type() == TClass && !engine::game().behaviourPairs) bname += defContainer->name() + "_";
                bname += name_ + "_" + p.name;
                auto b = std::make_unique<Behaviour>(defContainer, bname, v);
                // risp's initializeBehaviours 0x10037300: new CMC_Behaviour(scene, code, name) 0x1002a7f0 and
                // CMC_Scene::addObject, no init (the scene's onInit gives it its onInit with the rest of the vector)
                if (!engine::game().sceneSignalsUnflagged) b->init();
                Behaviour* bp = b.get();
                tmpBehs_.push_back({bp, bp->uid()});
                defContainer->adopt(std::move(b));
                addHandler(p.name, bp, {}, defContainer);
                if (!noSignalList_) flags_.insert(sig);  // flag of the matched list name
            } else {
                std::vector<std::string> params;
                std::string bname = v;
                size_t lp = v.find('(');
                if (lp != std::string::npos) {
                    bname = script::allTrim(v.substr(0, lp));
                    size_t rp = v.find(')');
                    std::string inner = script::allTrim(script::midRange(v, (int)lp + 1, rp == std::string::npos ? (int)v.size() : (int)rp));
                    params = script::tokenize(inner, ", \n\r");
                }
                // any object found makes the entry (a non behaviour is never run here)
                if (Object* o = defContainer->getObject(bname)) {
                    // toVector of what is between the parens only when there is a '(' (0x100019ce)
                    addHandler(p.name, dynamic_cast<Behaviour*>(o), params, defContainer, lp != std::string::npos, o);
                    if (!noSignalList_) flags_.insert(sig);
                }
            }
        }
    }
}

// BLOOMOO_SIGNALS=1: every signal raised, handled or not (for trace diffs)
static void traceSignal(const Object* o, const std::string& signal, bool handled) {
    static const bool on = std::getenv("BLOOMOO_SIGNALS") != nullptr;
    if (on) std::fprintf(stderr, "sig %s %s%s\n", o->name().c_str(), signal.c_str(), handled ? "" : " (none)");
}

bool dllTraceOn() {
    static const bool on = std::getenv("BLOOMOO_DLLTRACE") != nullptr;
    return on;
}

void dllTrace(const char* kind, const std::string& a) {
    if (dllTraceOn()) std::fprintf(stderr, "dll %s%s%s\n", kind, a.empty() ? "" : " ", a.c_str());
}

// CMC_Object::onSignal 0x10005880
bool Object::onSignal(const std::string& signal) { return onSignalTail(signal, false); }

// the list is the live one (getBehaviour, vtable 0x7c, once), its count read again every round
// (0x100770b8): an entry a handler removes shifts the rest, so the next one is skipped, and one
// it adds runs too. each triple's object gets vtable 0xa0(this, params, 1) whatever it is. true
// when the list has entries after the loop
bool Object::onSignalTail(const std::string& signal, bool tail) {
    if (auto* bp = engine::game().behaviourPairs) {
        // ric 0x100846f0 (no null test of the pair's behaviour): behaviourpairs_riwc_ric.cpp, signalNullBehaviourCalls
        return bp->onSignal(*this, signal, tail);
    }
    if (dllTraceOn()) dllTrace("sig", name_ + " " + signal);
    auto it = handlers_.find(signal);
    traceSignal(this, signal, it != handlers_.end());
    if (it == handlers_.end()) return false;
    const std::vector<Handler>* live = &it->second;
    for (size_t i = 0;; i++) {
        it = handlers_.find(signal);
        if (it == handlers_.end() || &it->second != live) {
            // removeAllBehaviours deleted the list under the loop: freed memory in the dll
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x100770b8 (the list freed under its signal)");
            return false;
        }
        if (i >= live->size()) break;
        Handler h = (*live)[i];
        if (!h.obj) continue;
        if (!Object::alive(h.obj, h.objUid)) {
            // nothing takes a deleted behaviour's triples off the objects that hold them (CNVLOADER RELEASE
            // 0x1004eb10 deletes the group's behaviours before its members' done): the vtable is read from
            // the freed block (0x100770a7, the heap's by then) and its +0xa0 called
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x100770a7 (+0xa0 of a freed behaviour)");
            continue;
        }
        if (!h.beh) {
            // +0xa0 of another kind of object: an unrelated slot
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x100770a9 (+0xa0 of a non behaviour)");
            continue;
        }
        // only the last can be left behind
        if (tail && i + 1 == live->size()) Behaviour::armTail();
        h.beh->run(this, h.hasParams ? &h.params : nullptr, true);
        if (Behaviour::hopPending()) Behaviour::hopPassedSignal();
    }
    return !live->empty();
}

// CMC_Object::onSignal(CXString, CXArray) 0x10006983: each entry in turn gets the params in
// place of its own, then the whole list runs (onSignal +0x94). with n entries every
// behaviour runs n times, once with the given params
bool Object::onSignal(const std::string& signal, const std::vector<std::string>& params) {
    if (auto* bp = engine::game().behaviourPairs) return bp->onSignalParams(*this, signal, params);
    auto it = handlers_.find(signal);
    if (it == handlers_.end()) return false;
    for (size_t i = 0;; i++) {
        it = handlers_.find(signal);
        if (it == handlers_.end() || i >= it->second.size()) break;
        uint32_t id = it->second[i].serial;
        std::vector<std::string> own = it->second[i].params;
        bool ownHas = it->second[i].hasParams;
        it->second[i].params = params;
        it->second[i].hasParams = true;
        onSignal(signal);
        it = handlers_.find(signal);
        if (it == handlers_.end()) break;
        for (auto& h : it->second)
            if (h.serial == id) {
                h.params = own;
                h.hasParams = ownHas;
            }
    }
    it = handlers_.find(signal);
    return it != handlers_.end() && !it->second.empty();
}

// CMC_Object::init 0x10004ba1: ONINIT through vtable 0x94 when flag 0 (the first name of the
// type's getBehavioursList) is set
void Object::init() {
    // risp's CMC_Object::init 0x10036ed0: onSignal("onInit") (vt 0x38), no flag
    if (engine::game().sceneSignalsUnflagged) {
        onSignal("ONINIT");
        return;
    }
    auto names = signalNames();
    if (!names.empty() && signalFlag(names[0])) onSignal("ONINIT");
}

// CMC_Object::clone(int) 0x10003a17 + clone(obj) 0x1000483b (bodies 0x100782d0, 0x10078310)
void Object::makeClones(int n) {
    for (int k = 0; k < n; k++)
        if (!cloneAs(nullptr)) {
            // CMC_Object's copy (vtable 0x18, 0x100782c0) is null and clone(obj) writes through it
            if (strictMode()) strictCrash("CMC_Object::clone 0x100782d0 (a type without a copy)");
            return;
        }
}

Object* Object::cloneAs(const std::string* as) {
    auto c = cloneObject();
    if (!c) return nullptr;
    c->isClone = true;
    c->setContainer(container_);
    c->name_ = as ? *as : name_ + "_" + std::to_string(++cloneCount);
    c->def = def;
    // the copy constructor takes +0x26, clone(obj) the signal flags and the handlers
    c->overrideSignals = overrideSignals;
    c->flags_ = flags_;
    // clone(obj) N 0x10078310 (W 0x100787a0, the same listing): with a table of size above 0,
    // a new CHashtable(0xb, 0.75) (the double at 0x10199138, 0x10078404), the source's keys in
    // getKeys order, each but ONINIT copied and put, then verifyBehaviour (vtable 0x68) of the
    // copy with it; a table left empty is deleted (+0x2c = 0)
    if (auto* bp = engine::game().behaviourPairs; bp && bp->cloneTable) bp->cloneTable(*this, *c);
    else if (handlerKeys_.exists() && handlerKeys_.size() > 0) {
        c->handlerKeys_.create(0xb, 0.75);
        for (const std::string& sig : handlerKeys_.keys()) {
            if (sig == "ONINIT") continue;
            auto it = handlers_.find(sig);
            if (it != handlers_.end()) {
                c->handlers_[sig] = it->second;
                c->handlerKeys_.put(sig);
            }
            // riwc's clone 0x1008d640 calls no verifyBehaviour on the copy
            if (!engine::game().behaviourPairs) c->verifyBehaviour(sig);
        }
        if (c->handlerKeys_.size() == 0) c->handlerKeys_.drop();
    }
    Object* made = c.get();
    if (container_) container_->adopt(std::move(c));
    // (without a container the copy goes with its unique_ptr, as before)
    return container_ ? made : this;
}

// CMC_Object::getCloneIdx 0x10005e75
int Object::cloneIdx() const {
    size_t p = name_.rfind('_');
    if (p == std::string::npos || p == 0 || p >= name_.size() - 1) return 0;
    return script::toNumber(name_.substr(p + 1));
}

static std::string dollarToCaret(std::string s) {
    for (auto& c : s)
        if (c == '$') c = '^';
    return s;
}

// getParameter 0x1000605f reads the argument vector unchecked: a missing one is garbage
static bool missingArg(const script::Args& a, size_t n, const char* fn) {
    if (a.size() >= n) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}

// CMC_Runner::run 0x10001e79, cases 0x60..0x6d. ctx.cont is the runner's container argument:
// the calling code's container, or the scene itself for a scene (CMC_Scene_Runner::run 0x100010f0)
Value Object::call(script::Ctx& ctx, const std::string& method, script::Args& a) {
    // getName 0x10001203: a new string with the name
    if (method == "GETNAME") return Value::ofStr(name_);
    if (method == "CLONE") {
        // clone 0x10004b79: the integer argument when there is one, else 1; vcall +0x4c clone(int)
        makeClones(a.empty() ? 1 : a[0].toInt());
        return {};
    }
    // getCloneIdx 0x10005010 -> CMC_Object::getCloneIdx 0x10005e75
    if (method == "GETCLONEINDEX") return Value::ofInt(cloneIdx());
    // getCloneNo 0x10001073 -> getClonesNo 0x10005f74 (+0x44)
    if (method == "GETCLONESNO") return Value::ofInt(cloneCount);
    // case 0x68: vcall +0x50 resetClones 0x1000461a, +0x44 = 0
    if (method == "RESETCLONES") {
        cloneCount = 0;
        return {};
    }
    // case 0x67: null, nothing shown
    if (method == "MSGBOX") {
        // riu's msgBox 0x10062150: with a scene (the runner's), MessageBoxA(window +0xc, toString (vt 0x14),
        // getName + " (" + typeToString(getType) + ")", MB_OK); the box is modal and the run goes on after it. to
        // stderr in both modes
        if (engine::game().runnerMsgBox && ctx.cont) {
            std::string caption = name_ + " (" + typeToString(type()) + ")";
            // vt 0x14: the variables' toString (CMC_Integer 0x10057360, CMC_Double 0x10048db0, CMC_Bool 0x100412b0,
            // CMC_String's getValue 0x1006f2c0) and CMC_Array's 0x100376f0 (the items joined by ","); CMC_Object's
            // slot is CXObject::toString 0x10085240, "" (0x100f3c54). other classes' slot 0x14 not read yet (open)
            int t = type();
            bool own = (t >= TInteger && t <= TDouble) || t == TArray;
            const std::string text = own ? toString() : std::string();
            std::fprintf(stderr, "%s: %s\n", caption.c_str(), text.c_str());
            // MessageBoxA(window +0xc, text, caption, MB_OK) at 0x10062215: the box (engine/msgbox.h) until it is
            // closed, the run waits in it; its answer is dropped and the method gives null. the other games' msgBox
            // (rikn 0x1007ee30, rikwa 0x1007f2c0, riwc 0x1004c190, ric 0x100466c0) is `return 0` with no box, risp
            // has no msgBox
            // enhanced mode: a developer's box (riu's two in the shipped scripts: s21_0_Warsztat's
            // middle click on the workshop, s49_obrazki's VAR_1 ONCHANGED) holds the game for nothing a player
            // needs: the line above alone. strict mode shows it, as the dll does
            if (strictMode()) engine::messageBoxA(text, caption, engine::kMbOk);
        }
        return {};
    }
    if (method == "ADDBEHAVIOUR") {
        // addBehaviour 0x10004acf: two arguments at least; '$' -> '^' in the signal, the
        // behaviour comes from the runner's container (null and non behaviours too) and goes
        // to vcall +0x6c with that container as owner
        if (a.size() < 2) return {};
        std::string sig = dollarToCaret(a[0].toStr());
        Object* o = ctx.cont ? ctx.cont->getObject(a[1].toStr()) : nullptr;
        std::vector<std::string> params;
        if (a.size() > 2) {
            // the param loop adds to its array before making one (esi still 0): a third
            // argument is a null call in the dll. default: they become the handler's params
            // riu's addBehaviour 0x10061f60 makes the CXArray(0x65) first and adds the arguments 2.. to it: no crash
            if (strictMode() && !engine::game().lineInterp) strictCrash("CMC_Runner::addBehaviour 0x1007ea30 (params)");
            for (size_t i = 2; i < a.size(); i++) params.push_back(a[i].toStr());
        }
        addHandler(sig, dynamic_cast<Behaviour*>(o), std::move(params), ctx.cont, -1, o);
        return {};
    }
    if (method == "REMOVEBEHAVIOUR") {
        // removeBehaviour 0x10004958 -> CMC_Object::removeBehaviour 0x10003e77: the entries the
        // runner's container attached; the list stays
        if (missingArg(a, 1, "CMC_Runner::removeBehaviour 0x1007ec10")) return {};
        // riwc: CMC_Runner::removeBehaviour 0x10099820 -> CMC_Object::removeBehaviour 0x1008d0a0 (vt 0x6c): the
        // signal's pair (getBehaviour, vt 0x74) out of the table and deleted, whoever attached it
        if (auto* bp = engine::game().behaviourPairs) {
            bp->remove(*this, dollarToCaret(a[0].toStr()));
            return {};
        }
        auto it = handlers_.find(dollarToCaret(a[0].toStr()));
        if (it == handlers_.end()) return {};
        auto& v = it->second;
        for (size_t i = 0; i < v.size();)
            if (v[i].owner == ctx.cont) v.erase(v.begin() + (long)i);
            else i++;
        return {};
    }
    if (method == "REMOVEBEHAVIOURFORCE") {
        // removeBehaviourForce 0x10006c85 -> 0x10006082: every entry of the signal
        if (missingArg(a, 1, "CMC_Runner::removeBehaviourForce 0x1007ece0")) return {};
        // the entries go, the list and its key stay
        auto it = handlers_.find(dollarToCaret(a[0].toStr()));
        if (it != handlers_.end()) it->second.clear();
        return {};
    }
    if (method == "REMOVEALLBEHAVIOURS") {
        // case 0x6b: vcall +0x78 removeAllBehaviours 0x10002cd9: handlers, flags and the
        // signal name list +0x28 go; later flags would be written before the array, none here
        handlers_.clear();
        handlerKeys_.drop();
        flags_.clear();
        noSignalList_ = true;
        // +0x30 deleted (the list only), the pointer cleared
        tmpBehs_.clear();
        return {};
    }
    if (method == "OVERIDESIGNALS") {
        // overideSignals 0x10006163: +0x26 = getParameterBool(0)
        if (missingArg(a, 1, "CMC_Runner::overideSignals 0x1007ee60")) return {};
        overrideSignals = a[0].toBool();
        return {};
    }
    if (method == "SEND") {
        // send 0x10004dcc (body 0x1007e6d0): CMC_String::getValue of args[0] as it is, no
        // getParameter: an expression stays uncalculated and any other type is read as a
        // string; "@..." goes out as it is, anything else as ONSIGNAL^name, through vcall +0x94
        if (missingArg(a, 1, "CMC_Runner::send 0x1007e6d0")) return {};
        const Value& first = a.slot(0);
        if ((first.lazy || first.obj || (first.type != VType::Str && first.type != VType::None)) && strictMode())
            strictCrash("CMC_Runner::send 0x1007e6d0 (args[0] read as a CMC_String)");
        // under the guards the text it stands for (an expression calculated once)
        std::string s = first.toStr();
        if (!s.empty() && s[0] == '@') onSignal(s);
        else onSignal("ONSIGNAL^" + s);
        return {};
    }
    if (method == "ADDTOGROUP" || method == "ADDTOARRAY") {
        // case 0x61 ADDTOGROUP is addToArray 0x10006280: target->vcall +0xa4(this), which is
        // CMC_Array::add 0x100023b0 (a copy) on an ARRAY and addObject on a container.
        // case 0x62 ADDTOARRAY is addToGroup 0x10004480: CMC_Groupped::add 0x1000306c on the
        // target's +0x48 list, this object once. the target is found in the runner's container
        bool group = method == "ADDTOGROUP";
        if (missingArg(a, 1, group ? "CMC_Runner::addToArray 0x1007e8c0" : "CMC_Runner::addToGroup 0x1007e7f0"))
            return {};
        Object* t = ctx.cont ? ctx.cont->getObject(a[0].toStr()) : nullptr;
        if (!t) return {};
        if (group) {
            if (auto* arr = dynamic_cast<Array*>(t)) {
                arr->items.push_back(value());
            } else if (auto* c = dynamic_cast<Container*>(t); c && c != this && !c->contains(this)) {
                // addObject registers it there, the object keeps its own container
                Container* own = container_;
                c->addObject(this);
                container_ = own;
            }
            // on a GROUP +0xa4 is next(int), on other types an unrelated slot: nothing here
            return {};
        }
        if (auto* g = dynamic_cast<Group*>(t)) {
            g->add(this, container_);  // CMC_Groupped::add 0x1000306c
        } else if (auto* arr = dynamic_cast<Array*>(t)) {
            // an ARRAY's +0x48 is its element vector: the object itself goes in
            bool has = false;
            for (auto& v : arr->items) has = has || v.var == this;
            if (!has) {
                Value v = value();
                v.var = this;
                arr->items.push_back(v);
            }
        }
        return {};
    }
    // nothing implements this: say so once per type and method when tracing (BLOOMOO_TRACE)
    static const bool trace = std::getenv("BLOOMOO_TRACE") != nullptr;
    if (trace) {
        static std::set<std::string> seen;
        std::string key = typeToString(type_) + "^" + method;
        if (seen.insert(key).second) std::fprintf(stderr, "unhandled %s (on %s)\n", key.c_str(), name_.c_str());
    }
    return {};
}

Value runMethod(Object& o, script::Ctx& ctx, const std::string& method, script::Args& args) {
    if (engine::game().noGrBufferInternet && (o.type() == TGrBuffer || o.type() == TInternet)) {
        // riwc's getRunner 0x1009a630 has no 0x7ea / 0x7eb case, initialize 0x10099970 makes neither
        // runner: the call goes through null. unreachable in riwc: its scripts make no GRBUFFER or
        // INTERNET object (object types)
        if (strictMode()) strictCrash("CMC_RunnerFactory::getRunner (no runner for the type: a call through null)");
        return {};
    }
    // risp: the runners' name chains and CMC_Runner::run (script/interp_risp.cpp)
    if (auto* r = engine::game().lineInterpRisp) return r->runMethod(o, ctx, method, args);
    if (auto lacks = engine::game().runnerLacks; lacks && lacks(o.type(), method)) return o.callLacking(ctx, method, args);
    return o.call(ctx, method, args);
}

}
