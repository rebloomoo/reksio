#include "objects/classobj.h"

#include "engine/engine.h"
#include "engine/paths.h"
#include "objects/behaviour.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

namespace bloomoo::objects {

ClassObj::ClassObj(Container* c, const script::CnvElement* e) : Container(c, e ? e->name : "", TClass), scene3c_(c) {
    if (!e) return;
    defFile = e->get("DEF");
    base = e->get("BASE");
    initHandlers(c, e);
}

ClassObj::ClassObj(Container* owner, std::string name, const ClassObj& cls) : Container(cls.container(), std::move(name), TClass) {
    isInstance = true;
    madeTemps = script::tempIds();
    scene3c_ = cls.scene3c_;
    defFile = cls.defFile;
    base = cls.base;
    container_ = owner;
    if (engine::Engine* en = cls.container() ? cls.container()->engine() : nullptr) setEngine(en);
    for (const std::string& b : script::tokenize(base, ",")) import(script::allTrim(b));
    import(defFile);
    if (engine_) engine_->initObjects(created_);
}

// whatever is still listed (an instance DELETE freed) stays alive and registered: the dll frees
// only the table and the vectors
ClassObj::~ClassObj() {
    for (auto& entry : owned_) (void)entry.second.release();
    owned_.clear();
    dropEntries();
    keepOnDestroy_ = true;
}

// the DESTRUCTOR lookup goes through runClass 0x1004e340 (getObject from this, the parents
// included; neither game has an object of that name), then unload 0x10025f10: the classes, the
// doneFirst objects and the rest done(1), all but scenes deleted, the table remade, ONDONE. at
// a scene unload this runs in the classes' first pass, so an instance's contents are done and
// deleted before the scene's own objects are done
void ClassObj::done() {
    bool found;
    runMethod("DESTRUCTOR", {}, found);
    unloadObjects();
    Object::done();
}

// getClassPath 0x100079f0: "$COMMON\CLASSES\" + name
void ClassObj::import(const std::string& file) {
    if (file.empty() || !engine_) return;
    std::string path = engine::resolveFile("$" + engine::folders().common + "\\CLASSES\\" + file, "");
    auto data = platform::vfs().read(path);
    if (!data) return;
    auto f = std::make_shared<script::CnvFile>(script::parseCnv(*data));
    auto objs = engine_->createObjects(this, f);
    created_.insert(created_.end(), objs.begin(), objs.end());
}

// runClass 0x10007a9f: getObject(method) from the instance (the parent chain included), the
// arguments as strings, setScene(instance) on the behaviour, run(instance, args, no
// condition), then a copy of __RETURN__ (also looked up through the parents)
Value ClassObj::runMethod(const std::string& method, const script::Args& args, bool& found) {
    found = false;
    Object* o = getObject(method);
    if (!o) return {};
    auto* b = dynamic_cast<Behaviour*>(o);
    if (!b) {
        // another object type gets the behaviour's vcalls +0x34 / +0xa0
        if (strictMode()) strictCrash("CMC_Class_Runner::runClass 0x1004e340");
        return {};
    }
    found = true;
    std::vector<std::string> params;
    // getParameterString (vt 0x40) of each argument, in order, once the method is found
    for (size_t i = 0; i < args.size(); i++) params.push_back(args[i].toStr());
    b->setContainer(this);
    // runClass 0x10007a9f: an array only for one or more arguments, else null
    b->run(this, args.empty() ? nullptr : &params, false);
    if (Object* r = getObject("__RETURN__")) return r->value();
    return {};
}

// the CMC_Runner methods every runner's table starts with (CMC_Runner::prepareMthHashSet
// 0x10004a48); the class runner's run(int) 0x10005f9c only has cases 1 and 2, so they do nothing
static bool isRunnerBase(const std::string& m) {
    static const char* base[] = {"SEND", "ADDTOGROUP", "ADDTOARRAY", "GETNAME", "CLONE", "ADDBEHAVIOUR",
                                 "GETCLONEINDEX", "MSGBOX", "RESETCLONES", "REMOVEBEHAVIOUR",
                                 "REMOVEBEHAVIOURFORCE", "REMOVEALLBEHAVIOURS", "GETCLONESNO", "OVERIDESIGNALS"};
    for (const char* b : base)
        if (m == b) return true;
    return false;
}

// CMC_Class_Runner::run(CXString) 0x10004205: NEW 0x100075ea and DELETE 0x10006708 (on a class
// or an instance alike), the CMC_Runner names null, any other name runs as a method
Value ClassObj::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "NEW") {
        if (a.empty() || !ctx.cont) {
            if (strictMode() && a.empty()) strictCrash("CMC_Class_Runner::_new 0x1004e1a0");
            return {};
        }
        // newInstance 0x10006dde (ctor, init), addObject in the calling container, CONSTRUCTOR
        // with the runner's whole argument vector, so $1 is the instance name. the name is
        // getParameter (+0x40) of the vector, then runClass (+0x50) builds the method's
        // params from the same vector: a "[...]" argument is calculated twice, the first one
        // for the name (WYKOPALISKA's CLSBDENEMYOBJ^NEW(["BDENEMY"+I2],...))
        Container* where = ctx.cont;
        auto inst = std::make_unique<ClassObj>(where, a[0].toStr(), *this);
        ClassObj* ip = inst.get();
        where->adopt(std::move(inst));
        bool found;
        return ip->runMethod("CONSTRUCTOR", a, found);
    }
    if (m == "DELETE") {
        if (a.empty() || !ctx.cont) {
            if (strictMode() && a.empty()) strictCrash("CMC_Class_Runner::_delete 0x1004e230");
            return {};
        }
        // _delete 0x10006708: getParameter (+0x40) for the name, then runClass (+0x50) with the
        // vector, which calculates a "[...]" argument again (as NEW)
        Object* o = ctx.cont->getObject(a[0].toStr());
        if (!o) return {};
        auto* inst = dynamic_cast<ClassObj*>(o);
        if (!inst) {
            // runClass treats the object as a container
            if (strictMode()) strictCrash("CMC_Class_Runner::_delete 0x1004e230");
            return {};
        }
        // _delete N 0x1004e230 / W 0x1004e6b0: DESTRUCTOR gets the arguments too, then the
        // runner's container (only) removes it (vt 0xa0) and vt 0 deletes it: ~CMC_Class, no done,
        // the contents neither done nor deleted. the instance's memory is kept here, so its
        // contents (alive and registered, as in the dll) do not point at freed memory
        bool found;
        Value r = inst->runMethod("DESTRUCTOR", a, found);
        auto own = ctx.cont->removeObject(inst);
        Container* holder = inst->container();
        if (holder && holder != ctx.cont && holder->contains(inst)) {
            // found through a parent, which still lists it: its unload calls done on the freed
            // instance and deletes it again. guarded: left there, alive
            if (strictMode()) strictCrash("CMC_Class_Runner::_delete 0x1004e230 (frees an instance a parent still lists)");
            (void)own.release();
            return r;
        }
        (void)own.release();
        return r;
    }
    if (isRunnerBase(m)) return {};
    bool found;
    return runMethod(m, a, found);
}

}
