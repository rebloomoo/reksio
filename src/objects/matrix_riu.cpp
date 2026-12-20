// the MATRIX object in riu (Reksio i UFO, RiU-piklib71): the PIKLIB71 side of Matrix.dll (src/matrix), as
// objects/world_riwc_ric.cpp is World.dll's. RiU-piklib71/PIKLIB71.dll, read with rea ghidra:
//   CMC_Scene::resolveDLLs 0x100675a0 splits DLLS on "," (DAT_100f28d8) and makes a CMC_DLLExModuleInterface 0x10048300
//   per name with CWindow::getEXEPath() + the name (no ".dll" added, no _chdir): LoadLibraryA; a failure only logs
//   "Error while loading dll " + the name (CWindow::toLog) and leaves the module's +0x18 unset; else GetProcAddress of
//   create / release / getModuleInterface and create(the scene). each initialize makes a new module vector (+0xc4).
//   CMC_Scene::resolveEx 0x100677b0: each module's interface (+0x18) vt 8 (CMatrix::resolve) on an element the scene's
//   resolve has no type for, the first object one makes. ~CMC_DLLExModuleInterface 0x10048480 (FreeLibrary, release)
//   is unreachable in riu, so the dll and its CMatrix stay to the process end.
// riu's one DLLS value is s44_511_Podkop's MATRIX.DLL (Application.def line 784); Matrix.dll is in the game root, the
// exe's folder. the engine's module types stand for resolveEx (engine.cpp moduleAnswers): MATRIX is answered while
// the scene has MATRIX.DLL in DLLS.
// the object's type id is Matrix's own: CMC_Object(scene, element, 0x2712 = 10002). PIKLIB71 has no name -> id table
// (no CMC_Object::getTypeId; no CMC_Scene_Runner::getObjects either) and
// its CMC_Object::typeToString 0x1005e700 has no case for 10002, so the 10003 that engine/scene.cpp's typeIdOf gives
// "MATRIX" (RiKN's getTypeId table, only GETOBJECTS reads it) is not reached in riu.
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/scene.h"
#include "matrix/matrix.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/dllmodule_riu_risp.h"
#include "objects/object.h"
#include "objects/variable.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <typeinfo>
#include <vector>

namespace bloomoo::objects {

namespace m = bloomoo::matrix;
using script::Value;

namespace {

engine::Engine* g_eng = nullptr;

Container* cont(m::Scene* s) { return reinterpret_cast<Container*>(s); }
m::Scene* scene(Container* c) { return reinterpret_cast<m::Scene*>(c); }
const script::CnvElement* elem(m::Element* e) { return reinterpret_cast<const script::CnvElement*>(e); }
m::Element* elem(const script::CnvElement* e) { return reinterpret_cast<m::Element*>(const_cast<script::CnvElement*>(e)); }

// the runner's CXVector of argument values
struct MatrixParams final : m::Params {
    script::Args& a;
    explicit MatrixParams(script::Args& a) : a(a) {}
    int count() const override { return (int)a.size(); }
};

class MatrixObject;

// Matrix.dll's view of PIKLIB71: one per process, as the dll's imports are
struct EngineHost final : m::Host {
    MatrixObject* making = nullptr;  // the object a CMC_Matrix ctor builds the base of

    void fault(const char* where) override {
        if (strictMode()) strictCrash(where);
    }
    std::string getPropertyValue(m::Element* e, const std::string& name) override { return e ? elem(e)->get(name) : ""; }
    m::Point getPropertyPointValue(m::Element* e, const std::string& name) override {
        if (!e) return {};
        auto p = elem(e)->getPoint(name);
        return {p.first, p.second};
    }
    int getPropertyIntValue(m::Element* e, const std::string& name) override { return e ? elem(e)->getInt(name) : 0; }
    // the field keeps the window only for LOAD's config; the engine stands for it
    m::Window* getWindow(m::Scene*) override { return reinterpret_cast<m::Window*>(g_eng); }
    void initializeBehaviours(m::CMC_Matrix*, m::Scene* s, m::Element* e) override;
    void runBehaviour(m::CMC_Matrix* self, const std::string& signal, const std::vector<std::string>& args) override;
    std::string configGetString(m::Window*, const std::string& section, const std::string& key) override {
        return iniGet(section, key);
    }
    std::vector<std::string> tokenize(const std::string& s, const std::string& delims) override {
        return script::tokenize(s, delims);
    }
    int toNumber(const std::string& s) override { return script::toNumber(s); }
    // CMC_Runner::run(int) PIKLIB71 0x10061b40 for an id Matrix's switch does not take: its own cases are 0x1000..0x1007,
    // the base's names, which MatrixObject::call sends to the engine before; -1 (a name neither table has) is null
    m::Result runnerBaseRun(int, m::CMC_Matrix*, m::Scene*, m::Params&) override { return std::nullopt; }
    static std::optional<script::Param> at(m::Params& p, int i, const char* fn) {
        auto& a = static_cast<MatrixParams&>(p).a;
        if (i < 0 || i >= (int)a.size()) {
            // CMC_Runner::getParameter 0x10061c40 reads the vector's slot i unchecked
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        // the runner's typed getter of slot i (each call one read)
        return a[(size_t)i];
    }
    int getParameterInteger(m::Params& p, int i) override {
        const std::optional<script::Param> v = at(p, i, "CMC_Runner::getParameterInteger 0x10061ce0 past the end (Matrix)");
        return v ? v->toInt() : 0;
    }
    std::string getParameterString(m::Params& p, int i) override {
        const std::optional<script::Param> v = at(p, i, "CMC_Runner::getParameterString 0x10061d20 past the end (Matrix)");
        return v ? v->toStr() : "";
    }
};

EngineHost& host() {
    static EngineHost h;
    return h;
}

// the CMC_Matrix as a script object: CMC_Object(scene, element, 0x2712) is this object's base
class MatrixObject final : public Object {
public:
    MatrixObject(Container* c, const script::CnvElement* e) : Object(c, e->name, m::CMC_Matrix::kTypeId) {
        host().making = this;
        m_ = m::getModuleInterface()->resolve(scene(c), elem(e));
        host().making = nullptr;
        if (m_) m_->owner = this;
    }
    ~MatrixObject() override {
        // the scene's unload deletes the object through vt 0 (0x10004c10 with 1)
        if (m_) m::CMC_Matrix::deletingDtor(m_, 1);
    }
    bool valid() const { return m_ != nullptr; }
    const m::CMC_Matrix* matrix() const { return m_; }
    bool ownRunner() const override { return true; }
    std::vector<std::string> signalNames() const override { return m::CMC_Matrix::getBehavioursList(); }

    // the object's runner (vt +0x4c, made on the first call) resolves the name: Matrix's 19 ids go to its run
    // (vt +0x3c), the rest (CMC_Runner's own names, or none) to the engine's base object
    Value call(script::Ctx& ctx, const std::string& name, script::Args& a) override {
        m::Runner* r = m_->getRunner();
        int id = r->methodId(name);
        if (id < 0) return Object::call(ctx, name, a);
        MatrixParams p(a);
        m::Result res = r->run(id, m_, scene(ctx.cont), p);
        if (!res) return {};
        if (res->kind == m::Variable::Bool) return Value::ofBool(res->b);
        return Value::ofInt(res->i);
    }

private:
    m::CMC_Matrix* m_ = nullptr;
};

void EngineHost::initializeBehaviours(m::CMC_Matrix*, m::Scene* s, m::Element* e) {
    if (making && e) making->initHandlers(cont(s), elem(e));
}

// CMC_Object::getBehaviour PIKLIB71 0x1005f5d0 (vt +0x58): the hashtable (+0x24) value under the signal, a CXPair of
// one behaviour (+0x18) and its params (+0x1c), or 0 without a table or an entry. Matrix then calls the pair's +0x18
// vt +0x60 (CMC_Behaviour::run 0x1003e4c0) with the object, its own array and true, unchecked: a pair without a
// behaviour is a call through a null (or another class's) vtable. the engine's table keeps the pair as the first
// handler of the signal
void EngineHost::runBehaviour(m::CMC_Matrix* self, const std::string& signal, const std::vector<std::string>& args) {
    auto* o = static_cast<MatrixObject*>(self ? self->owner : nullptr);
    if (!o) return;
    const std::vector<Handler>* hs = o->handlersFor(signal);
    if (!hs || hs->empty()) return;
    Handler h = (*hs)[0];
    if (!h.beh) {
        fault("Matrix 0x10001e00 (vt 0x60 of a pair without a behaviour)");
        return;
    }
    if (h.obj && !Object::alive(h.obj, h.objUid)) {
        fault("Matrix 0x10001e00 (vt 0x60 of a freed behaviour)");
        return;
    }
    h.beh->run(o, &args, true);
}

}  // namespace

// game().registerPlugins: MATRIX a module type of MATRIX.DLL
void registerMatrixDll(engine::Engine& eng) {
    g_eng = &eng;
    eng.registerType("MATRIX", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        // resolveEx 0x100677b0: no interface (the dll did not load) makes nothing
        if (!m::getModuleInterface()) return nullptr;
        auto o = std::make_unique<MatrixObject>(c, e);
        if (!o->valid()) return nullptr;
        return o;
    });
    eng.registerModuleType("MATRIX", "MATRIX.DLL");
}

// resolveDLLs 0x100675a0 for each DLLS name: LoadLibraryA(exe path + name) loads Matrix.dll for MATRIX.DLL (and for
// MATRIX, which LoadLibraryA gives the default ".dll"; the file system has no case); any other name fails and is
// logged. the first load runs the dll entry, later ones only count; create(scene) keeps the first CMatrix.
// a failed module's +0x18 is never set and resolveEx would call through it on the scene's next unknown type: no riu
// scene names another dll, so that is not reached
void loadModulesMatrixDll(engine::SceneBase& s) {
    // each name a CMC_DLLExModuleInterface 0x10048300 (dllmodule_riu.cpp), kept to the process end as the scene's
    // module vector is (its dtor is unreachable)
    static std::vector<std::unique_ptr<DllExModuleRiu>> modules;
    Container* c = static_cast<Container*>(&s);
    auto load = [c](const std::string& n, DllExports& out) {
        if (!script::equalsIgnoreCase(n, "MATRIX.DLL") && !script::equalsIgnoreCase(n, "MATRIX")) return false;
        m::loadMatrixDll();
        out.create = [c]() { m::create(host(), scene(c)); };
        out.release = []() { m::release(); };
        out.getInterface = []() -> void* { return m::getModuleInterface(); };
        return true;
    };
    for (const std::string& n : script::tokenize(s.dlls, ",")) modules.push_back(std::make_unique<DllExModuleRiu>(n, load));
}

// the script object's class, for the save state's type table (objects/matrix_state_riu.cpp)
const std::type_info& matrixObjectType() { return typeid(MatrixObject); }

const m::CMC_Matrix* matrixOf(const Object* o) {
    auto* mo = dynamic_cast<const MatrixObject*>(o);
    return mo ? mo->matrix() : nullptr;
}

}  // namespace bloomoo::objects
