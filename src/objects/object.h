#pragma once
// CMC_Object: named script object living in a container, with signal handlers
#include "engine/state/io.h"
#include "objects/nametable.h"
#include "script/value.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace bloomoo::script {
struct CnvElement;
struct Ctx;
}

namespace bloomoo::objects {

using script::Value;
using script::VType;

class Container;
class Behaviour;
struct XArchive;

// a CXString's heap block byte by byte, -1 where the bytes are the heap's own (malloc leaves them):
// what the toString slots (vt 0x1c) that join texts build, CMC_Structure::toString and
// CMC_Database::save among them (the stored length can run past the text after a padded field).
// the helpers are in structure.h
struct CxBuf {
    std::vector<int> block;
    int len = 0;   // +4
    int cap = 0;   // +8
    bool foreign = false;  // a heap byte was read, or a write left the block
};

// BLOOMOO_DLLTRACE=1: the lines tools/winetrace/patch_dll.py makes the original dll print, at
// the same points (CWindow::Tick, CMC_Object::onSignal, CMC_Behaviour::run, CMC_Runner::run
// by name), so a run here and one under wine can be diffed (wine side by side)
bool dllTraceOn();
void dllTrace(const char* kind, const std::string& a);

// type ids from CMC_Object::getTypeId
enum TypeId : int {
    TInteger = 1, TString = 2, TBool = 3, TDouble = 4, TVariable = 5,
    TCondition = 10, TComplexCondition = 11, TExpression = 12, TBehaviour = 13,
    TMouse = 100, TKeyboard = 101, TRandom = 102, TCanvasObserver = 103,
    TApplication = 1000, TEpisode = 1001, TScene = 1002,
    TAnimo = 2000, TButton = 2001, TFont = 2002, TSequence = 2004, TSound = 2005,
    TText = 2006, TTimer = 2007, TImage = 2008, TEditBox = 2009,
    TNetPeer = 2010, TNetServer = 2011, TNetClient = 2012, TDialog = 2013,
    TFilter = 2014, TStaticFilter = 2015, TVector = 2016, TPath = 2017, TFifo = 2018, TLifo = 2019, TCanvas = 2020, TPattern = 2021, TScroll = 2022, TJoystick = 2023, TMovie = 2024,
    TInternet = 2027,
    TGroup = 3000, TArray = 3001, TStructure = 3002, TDatabase = 3003, TClass = 3004,
    TVirtualGfx = 3005, TMultiArray = 3006, TMusic = 4001,
    // CMC_CNVLoader ctor 0x1004e800 (W 0x1004ec80): push 0x2ee0
    TCnvLoader = 12000, TSystem = 11000,
};

std::string typeToString(int type);
// CMC_RunnerFactory::getRunner N 0x10003607 (W the same): whether the type has a runner of its own
// (0 dummy, 1..4 and 0xc variable, 10 / 11 condition, 0xd .. 12000 as the switch)
bool factoryRunner(int type);

// one entry of a signal's handler list (CXTriple: behaviour, params)
struct Handler {
    Behaviour* beh = nullptr;    // null when the name found no behaviour; the entry still counts
    Object* obj = nullptr;       // the object the triple holds (+0x10), a behaviour or not
    std::vector<std::string> params;
    Container* owner = nullptr;  // container that attached it, used by REMOVEBEHAVIOUR
    uint32_t serial = 0;         // identity while a handler list changes under onSignal
    std::string behName;         // what initializeBehaviours without an element looks up again
    // the entry's CXArray exists: "BEH(...)" in a definition, ADDBEHAVIOUR with params, the
    // array onSignal(signal, params) puts in. a plain "BEH" or {code} has none (null), so the
    // behaviour runs without params and its entries do not setParams their inline code
    bool hasParams = false;
    // the uid of obj when the entry was made: a table that outlives the object (riwc keeps what a scene
    // attached after the scene is gone) still holds the pointer
    uint64_t objUid = 0;
};

// riwc's behaviour table, one CXPair(behaviour, params) per signal (GameProfile::behaviourPairs, behaviourpairs_riwc_ric.cpp)
struct BehaviourPairs {
    // CMC_Object::addBehaviour
    void (*add)(Object& o, const std::string& signal, Behaviour* beh, std::vector<std::string> params,
                Container* owner, bool withArray, Object* obj);
    // CMC_Object::onSignal(CXString)
    bool (*onSignal)(Object& o, const std::string& signal, bool tail);
    // CMC_Object::onSignal(CXString, CXArray*)
    bool (*onSignalParams)(Object& o, const std::string& signal, const std::vector<std::string>& params);
    // CMC_Object::removeBehaviour(CXString): the signal's pair
    void (*remove)(Object& o, const std::string& signal);
    // CMC_Object::clone(CMC_Object*)'s table part, when the game's table is not KeyTable's (riu)
    void (*cloneTable)(const Object& src, Object& dst) = nullptr;
};

// riu's +0x24 table (behaviourpairs_riu.h)
struct RiuPairTable;

class Object {
public:
    Object(Container* c, std::string name, int type);
    virtual ~Object();
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;

    const std::string& name() const { return name_; }
    void setName(std::string n) { name_ = std::move(n); }
    // a number no other object gets, and whether the object it was read from still lives (a
    // pointer the dll keeps from a parse can outlive its object)
    uint64_t uid() const { return uid_; }
    static bool alive(const Object* o, uint64_t uid);
    int type() const { return type_; }
    Container* container() const { return container_; }
    void setContainer(Container* c) { container_ = c; }

    bool temp = false;              // created by @INT and friends (CMC_Object+0x25)
    // CMC_Object::isTemporary N 0x1000ff10 / W 0x100100b0 (+0x25) and setAsTemporary N 0x1000ff20 /
    // W 0x100100c0 (+0x25 = 1). unreachable in RiKN/RiKwA: each body's only reference is its stub
    // (N 0x10001c0d, 0x10003eea), whose only one is the export table
    bool isTemporary() const { return temp; }
    void setAsTemporary() { temp = true; }
    const script::CnvElement* def = nullptr;

    // signal names this type reacts to (getBehavioursList)
    virtual std::vector<std::string> signalNames() const { return {}; }
    // CMC_Object::initializeBehaviours from the definition
    void initHandlers(Container* defContainer, const script::CnvElement* e);
    // CMC_Object::addBehaviour 0x1000183e; the owner defaults to this object's container
    // hasParams -1: params given (non empty) means an array
    void addHandler(const std::string& signal, Behaviour* beh, std::vector<std::string> params = {},
                    Container* owner = nullptr, int hasParams = -1, Object* obj = nullptr);
    void removeHandlers(const std::string& signal);
    bool hasHandler(const std::string& signal) const;
    // CMC_Object::onSignal 0x10005880 (vtable +0x94): runs every handler, true when at least one
    // existed. CMC_Scene overrides it
    virtual bool onSignal(const std::string& signal);
    // the same with nothing left to do in the caller, see Behaviour::setHopFrom
    bool onSignalTail(const std::string& signal, bool tail);
    // CMC_Object::onSignal(CXString, CXArray) 0x10006983
    bool onSignal(const std::string& signal, const std::vector<std::string>& params);
    // CMC_Object+0x34: set by addBehaviour for a name of getBehavioursList (the part before '^'),
    // kept by removeBehaviour, cleared by removeAllBehaviours and flushBehList
    bool signalFlag(const std::string& signal) const { return flags_.count(signal) > 0; }
    void clearSignalFlags() { flags_.clear(); }
    // CMC_Object::onSceneDone 0x10002527 (vtable 0x9c): entries the unloading scene attached go,
    // a list left empty leaves the table
    void onSceneDone(Container* scene);
    // CMC_Object::getBehaviour 0x10004a4d (vtable 0x7c): the entries of exactly that signal key
    const std::vector<Handler>* handlersFor(const std::string& signal) const {
        auto it = handlers_.find(signal);
        return it == handlers_.end() ? nullptr : &it->second;
    }
    // CMC_Object::getTmpBehList 0x10004f52 (vtable 0x84)
    // an entry of +0x30 and the uid its behaviour had: a container that drops the behaviour (adopt replacing one of
    // the same name, a DELETE) leaves the entry, and the next object can be allocated at its address
    struct TmpBeh {
        Behaviour* p = nullptr;
        uint64_t uid = 0;
    };
    const std::vector<TmpBeh>& tmpBehList() const { return tmpBehs_; }
    // CHashtable::getKeys 0x1002b030 on +0x2c
    std::vector<std::string> handlerKeyOrder() const { return handlerKeys_.keys(); }
    bool handlerTableExists() const { return handlerKeys_.exists(); }
    // CMC_Object::serialize, the thunk N 0x10040480 (W 0x100408d0) to the stub 0x100016bd, body N
    // 0x100788b0 (W 0x10078d40, the same listing). storing: the name (+0x10), the key count of
    // +0x2c (0 without a table), then per key in getKeys order the key and the "behaviour" read as
    // +0x2c's old CXPair(behaviour, params): the value is a CXVector, so its +0x10 (the float 0.75,
    // 0x3f400000) is taken as the object and getName reads through it, a crash on the first key.
    // loading: the name, the count, above 0 a new CHashtable(0x65, 0.75) at +0x2c (the old one
    // leaked), and count times key, behaviour name, param count and params into a CXPair of a
    // plain CMC_Object(name, 0) and a CXArray(n, 0.75) (null for n <= 0), put under the key.
    // unreachable in RiKN/RiKwA: only the types' serialize (vt 0x98) call it, and those only from
    // STOREBINARY and the binary scene; no ^STOREBINARY( in either game
    void serializeBase(XArchive& ar);
    // vt 0x98, serialize: the stub 0x100016bd (CMC_Object's, above) in every vtable that has no
    // body of its own (N: CMC_Object, CMC_ObjectsContainer, CMC_Behaviour_Entry, CMC_Behaviour
    // 0x100415c0 (a jmp to it), CMC_BasicCondition 0x10040480, CMC_CanvasObserver, CMC_CNVLoader,
    // CMC_Database, CMC_Dialog, CMC_GrBuffer, CMC_Groupped, CMC_Internet, CMC_Keyboard, CMC_Mouse,
    // the net classes, CMC_System, CMC_VirtualGraphicsObject, CMC_Class, CMC_Joystick, CMC_Movie
    // and the queues: slot 0x98 of the 55 vtables that name getRunner 0x10004a66, read in N).
    // the types with a body of their own override it. reached only from CMC_Scene::serialize,
    // which only STOREBINARY reaches: unreachable in RiKN/RiKwA (no ^STOREBINARY( in either game)
    virtual void archive(XArchive& ar) { serializeBase(ar); }
    // the CXPairs a loading serializeBase put into +0x2c: the dll's later lookups read them as the
    // CXVector they expect (not modelled; lookups here see none of them)
    struct SerialPair {
        std::string key, behName;
        bool hasParams = false;
        std::vector<std::string> params;
    };
    const std::vector<SerialPair>& serialPairs() const { return serialPairs_; }
    // vt 0x64 getRunner: CMC_Object's 0x10004a66 is null and no CMC_ class of either dll overrides
    // it (all 56 vtables name it); CMC_Inertia (Inertia.dll vtable 0x1001855c, slot 0x64
    // 0x1000a760) has its own
    virtual bool ownRunner() const { return false; }
    bool overrideSignals = true;  // +0x26, OVERIDESIGNALS: addBehaviour drops the old handlers first
    // CMC_Object::overideSignals N 0x10010040 / W 0x100101e0: +0x26 = the byte. the runners'
    // OVERIDESIGNALS writes the field inline. unreachable in RiKN/RiKwA: the body's only reference
    // is its stub, whose only one is the export table
    void overideSignals(bool v) { overrideSignals = v; }

    // called once all objects of the container exist (CMC_Object::init fires ONINIT)
    virtual void init();
    // doneFirst / done hooks for unload ordering
    virtual bool doneFirst() const { return false; }
    // done(true) from CMC_ObjectsContainer::unload 0x100074eb; done() here is done(false)
    virtual void doneOnUnload() { done(); }
    // CMC_Object::done 0x100066cc: ONDONE when its signal flag is set
    virtual void done();

    // the runner: executes a script method. base implements CMC_Runner methods
    virtual Value call(script::Ctx& ctx, const std::string& method, script::Args& args);
    // a name the game's runner table lacks (GameProfile::runnerLacks): null, the run's switch has no case
    // for -1; a group passes it on to its members
    virtual Value callLacking(script::Ctx& ctx, const std::string& method, script::Args& args) { return {}; }
    virtual bool isVariable() const { return false; }
    // value view used when the object is read as a parameter
    virtual Value value() const { return Value::ofStr(name_); }
    // vt 0x1c, toString, as the block the dll's CXString holds. CMC_Object's 0x10078df0 (W
    // 0x10079280, the stub 0x10004223 / W 0x100042fa) is a copy of the name (+0x10). slot 0x1c of
    // the 56 vtables that name getRunner (read N and W): 43 keep it; the variables (BOOL,
    // DOUBLE, INTEGER, STRING) give their value's text, ARRAY, MULTIARRAY, STRUCTURE their own
    // (collections, structure), GROUP N 0x10060c70, FILTER N 0x1005b3e0 and STATICFILTER N
    // 0x1008c3f0 "Filter", PATH N 0x1007bef0 and VECTOR N 0x1009f750 below their classes
    virtual CxBuf toStringBuf() const;
    // the text a strcpy of that copy reads (up to its NUL); a heap byte read stops in strict mode
    std::string toString() const;

    // clone support (CMC_Object::clone): a fresh copy of this object, or null if unsupported
    virtual std::unique_ptr<Object> cloneObject() { return nullptr; }
    // vtable 0x68, verifyBehaviour(key): CMC_Object's 0x100072b6 passes and does nothing; ANIMO
    // and IMAGE register their mouse listener for a click / release / focus key
    virtual void verifyBehaviour(const std::string& key) { (void)key; }
    // CMC_Object::clone(int)
    void makeClones(int n);
    // one copy of clone(int)'s loop: named as (a save state's load makes a clone again under its name), else
    // NAME_<the next clone count>. null for a type without a copy
    Object* cloneAs(const std::string* as);
    // CMC_Object::getCloneIdx: number after the last '_' of the name
    int cloneIdx() const;
    int cloneCount = 0;   // +0x44
    bool isClone = false; // +0x24
    // CMC_Object::isClone N 0x1000ffe0 / W 0x10010180: the byte +0x24. unreachable in RiKN/RiKwA:
    // the body's only reference is its stub, whose only one is the export table
    bool getIsClone() const { return isClone; }
    // for a save state (engine/state/objectset.h): the temp_N counter when a script call began to make this object
    // and what came with it (a class instance, a CNVLOADER file's group), so a load makes the same names again; -1
    // for everything else. nothing else reads it
    int madeTemps = -1;
    // the last uid given and the objects alive: whether anything was made or freed between two reads
    static uint64_t lastUid();
    static size_t liveCount();

#ifdef BLOOMOO_STATE_TEST_LAYOUT
    // the round trip's second build: every object laid out another way, nothing reads it
    uint64_t stateTestPad_[3] = {1, 2, 3};
#endif

protected:
    // a save state's part of each class (engine/state/registry.h)
    template <class T>
    friend struct engine::state::StateIo;
    // riwc's and ric's table (behaviourpairs_riwc_ric.cpp)
    friend struct RiwcObject;
    friend struct RiuObject;
    friend struct RispPairs;
    // riu's +0x24 CHashtable, made by the first addBehaviour (behaviourpairs_riu.cpp)
    std::shared_ptr<RiuPairTable> riuPairs_;
    uint64_t uid_;
    std::string name_;
    int type_;
    Container* container_;
    std::map<std::string, std::vector<Handler>> handlers_;
    // +0x2c's keys in the dll's put order and buckets (the map above answers every lookup)
    KeyTable handlerKeys_;
    void keyPut(const std::string& signal);
    void keyRemove(const std::string& signal);
    std::set<std::string> flags_;
    bool noSignalList_ = false;  // +0x28 dropped by removeAllBehaviours: no more flags
    // +0x30, the behaviours this object's "{...}" handlers made (getTmpBehList 0x10004f52). the
    // dll deletes the CXVector in initializeBehaviours (then makes a new one), removeAllBehaviours
    // and the destructor; ~CXVector 0x100075fe frees only the array, the behaviours stay in their
    // container, so nothing still referenced is freed. clones start without one (CMC_Animo::clone
    // 0x10001771 builds through the (container, CAnimo6*) ctor, +0x30 = 0)
    std::vector<TmpBeh> tmpBehs_;
    std::vector<SerialPair> serialPairs_;
};

// an object pointer kept from a parse (the entry's +0x6c, +0xa4, +0xb8, an & argument): the dll
// reads it as it is, freed or not; live() is null once the object is gone
struct ObjRef {
    Object* p = nullptr;
    uint64_t uid = 0;
    ObjRef() = default;
    explicit ObjRef(Object* o) : p(o), uid(o ? o->uid() : 0) {}
    explicit operator bool() const { return p != nullptr; }
    Object* live() const { return p && Object::alive(p, uid) ? p : nullptr; }
};

// a script method call by name, CMC_Runner::run(CXString): call(), or callLacking() for a name the
// running game's runner does not have
Value runMethod(Object& o, script::Ctx& ctx, const std::string& method, script::Args& args);

}
