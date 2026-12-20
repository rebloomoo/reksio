// the WORLD objects in the game (riwc and ric): the BlooMooDLL side of World.dll (src/world) and Sekai.dll (src/sekai).
// RiWC-Patched/BlooMooDLL.dll, read with rea ghidra:
//   CMC_Scene::initialize 0x1009d080 calls resolveDLLs (vt 0xa0) with DLLS before the cnv when DLLS is set;
//   CMC_Scene::resolveDLLs 0x1009e610 tokenizes it and makes a CMC_DLLExModuleInterface 0x10066e00 per name:
//   ".dll" added when the name has no '.', LoadLibraryA in the dll folder (DAT_10331a44, _chdir there and back),
//   GetProcAddress of create / release / getModuleInterface, create(the scene), and the interface kept (+0x20).
//   the module's dtor 0x10066f80 (FreeLibrary, release) is unreachable in riwc, so a module stays loaded.
//   CMC_Scene::resolveEx 0x1009e7f0: every module interface's vt 8 (CWorld::resolve) on an element the
//   factory has no type for, the first object one makes. the engine's module types stand for that walk
//   (engine.cpp moduleAnswers): WORLD is answered while the scene has WORLD in DLLS.
// World's runner is its own (CMC_World vt +0x60, 0x100038d0): BlooMoo's resolveMethod gives CMC_Runner's ids
// (0x60..0x6b, put first) before World's (1..0x55), and World's run 0x10007190 sends an id outside its jump
// table to CMC_Runner::run, so CMC_Runner's names stay the base object's here.
#include "engine/engine.h"
#include "engine/game.h"
#include "engine/scene.h"
#include "engine/state/registry.h"
#include "engine/timers.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/container.h"
#include "objects/gfxref.h"
#include "objects/object.h"
#include "objects/variable.h"
#include "objects/world_riwc.h"
#include "platform/vfs.h"
#include "sekai/host.h"
#include "sekai/variant.h"
#include "world/cworld.h"
#include "world/sekai_link.h"
#include "world/world.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/methodids.h"
#include "script/xstring.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace bloomoo::objects {

namespace w = bloomoo::riwc::world;
using script::Value;

namespace {

engine::Engine* g_eng = nullptr;
// the folder a WORLD's Sekai opens its .sek files in: the process's current folder, which CMC_Scene::initialize
// 0x1009d080 left at the scene's data folder when the WORLD was made
std::string g_sekDir;

Container* cont(w::Container* c) { return reinterpret_cast<Container*>(c); }
const script::CnvElement* elem(w::Element* e) { return reinterpret_cast<const script::CnvElement*>(e); }

// the CGraphicsObject a LINK record moves: CGraphicsObject::Invalidate (vt 0x104) marks the dirty rect, which only the
// refresh regions of strict mode use (ric, gfx/refreshregion_riwc_ric_riu_risp.cpp; default mode draws the whole screen
// each frame); setPosition (vt 0x58) is the object's
struct LinkedGfx final : w::GraphicsObject {
    gfx::Drawable* d;
    explicit LinkedGfx(gfx::Drawable* d) : d(d) {}
    void invalidate() override {
        if (gfx::regionDll() == 3) gfx::Canvas::gfxInvalidate(*d);
    }
    void setPosition(int x, int y) override { gfxSetPosition(d, x, y); }
};

// CMC_Object::onSignal(CXString) 0x1008c3b0 on a linked object, through its pointer: an object that is gone is a use
// after free in the dll
struct LinkedObject final : w::SignalTarget {
    Object* o;
    uint64_t uid;
    explicit LinkedObject(Object* o) : o(o), uid(o->uid()) {}
    // save states: the wrapper of a target that was gone at the save
    LinkedObject() : o(nullptr), uid(0) {}
    void onSignal(const std::string& s) override {
        if (!Object::alive(o, uid)) {
            if (strictMode()) strictCrash("CMC_Object::onSignal 0x1008c3b0 (a linked object that is gone)");
            return;
        }
        o->onSignal(s);
    }
};

// the parameters a World handler reads, the runner's CXVector of argument values
struct WorldParams final : w::Params {
    script::Args& a;
    explicit WorldParams(script::Args& a) : a(a) {}
    int count() const override { return (int)a.size(); }
    // CMC_Object::getType of element i: a variable's own type (1 INTEGER .. 4 DOUBLE), else the object's
    int typeAt(int i) const override {
        if (i < 0 || i >= (int)a.size()) {
            if (strictMode()) strictCrash("CXVector::get past the end (World SETACTIVE 0x1000e9a0)");
            return 0;
        }
        // the element itself (CXVector::get), no getParameter: an expression is a CMC_Expression (0xc)
        const Value& v = a.slot((size_t)i);
        if (v.obj) return v.obj->type();
        if (v.lazy) return objects::TExpression;
        return (int)v.type;
    }
    // CMC_Double::setValue straight on element i (GETMOVEDISTANCE 0x1000eaf0, no type test in World): the
    // variable the argument named; anything else is not a CMC_Double
    void setDoubleAt(int i, double d) override {
        auto* v = i >= 0 && i < (int)a.size() ? dynamic_cast<Variable*>(a.slot((size_t)i).var) : nullptr;
        if (!v || v->vtype() != script::VType::Dbl) {
            if (strictMode()) strictCrash("CMC_Double::setValue on a parameter that is no DOUBLE (World 0x1000eaf0)");
            return;
        }
        v->set(Value::ofDbl(d));
    }
};

class WorldObject;
}  // namespace
}  // namespace bloomoo::objects
// save states: the WORLD object's record has nothing of its own, its world is the SEKA section's
// (world_state_riwc_ric.cpp); the class is this file's, so its entry is too
template <>
struct bloomoo::engine::state::StateIo<bloomoo::objects::WorldObject> {
    static void save(SaveCtx&, Writer&, const bloomoo::objects::WorldObject&) {}
    static void load(LoadCtx&, Reader&, bloomoo::objects::WorldObject&) {}
};
namespace bloomoo::objects {
namespace {

// World.dll's view of BlooMooDLL: one per process, as the dll's imports are
struct EngineHost final : w::Host {
    WorldObject* making = nullptr;  // the object a CMC_World ctor builds the base of
    std::map<gfx::Drawable*, std::unique_ptr<LinkedGfx>> gfx;
    std::map<Object*, std::unique_ptr<LinkedObject>> objs;

    w::ISekai* newSekai() override { return w::newLinkedSekai(); }
    void objectCtor(w::CMC_World*, w::Container*, w::Element*, int) override {}
    void objectDtor(w::CMC_World*) override {}
    void initializeBehaviours(w::CMC_World*, w::Container* c, w::Element* e) override;
    std::string getPropertyValue(w::Element* e, const std::string& name) override { return e ? elem(e)->get(name) : ""; }
    void messageBox(const std::string& text, const std::string& caption) override {
        std::fprintf(stderr, "%s: %s\n", caption.c_str(), text.c_str());
    }
    w::GraphicsObject* getGraphicsObject(w::Container* c, const std::string& name) override {
        gfx::Drawable* d = c ? graphicsObject(cont(c), name) : nullptr;
        if (!d) return nullptr;
        auto& slot = gfx[d];
        if (!slot) slot = std::make_unique<LinkedGfx>(d);
        return slot.get();
    }
    w::SignalTarget* getObject(w::Container* c, const std::string& name) override {
        Object* o = c ? cont(c)->getObject(name) : nullptr;
        if (!o) return nullptr;
        auto& slot = objs[o];
        if (!slot || !Object::alive(slot->o, slot->uid)) slot = std::make_unique<LinkedObject>(o);
        return slot.get();
    }
    void runnerCtor() override {}
    void runnerPrepareBase() override {}
    void runnerDtor() override {}
    // CMC_Runner::run(int) 0x10099130 for an id World's table does not take: only BlooMoo's own ids get here from a
    // name, and those are dispatched by name before (WorldObject::call); -1, a name neither table has, is null
    w::Result runnerBaseRun(int, w::CMC_World*, w::Container*, w::Params&) override { return std::nullopt; }
    static std::optional<script::Param> at(w::Params& p, int i, const char* fn) {
        auto& a = static_cast<WorldParams&>(p).a;
        if (i < 0 || i >= (int)a.size()) {
            if (strictMode()) strictCrash(fn);
            return std::nullopt;
        }
        // the runner's typed getter of slot i (each call one read)
        return a[(size_t)i];
    }
    int getParameterInteger(w::Params& p, int i) override {
        const std::optional<script::Param> v = at(p, i, "CMC_Runner::getParameterInteger past the end (World)");
        return v ? v->toInt() : 0;
    }
    double getParameterDouble(w::Params& p, int i) override {
        const std::optional<script::Param> v = at(p, i, "CMC_Runner::getParameterDouble past the end (World)");
        return v ? v->toDbl() : 0;
    }
    bool getParameterBool(w::Params& p, int i) override {
        const std::optional<script::Param> v = at(p, i, "CMC_Runner::getParameterBool past the end (World)");
        return v ? v->toBool() : false;
    }
    std::string getParameterString(w::Params& p, int i) override {
        const std::optional<script::Param> v = at(p, i, "CMC_Runner::getParameterString past the end (World)");
        return v ? v->toStr() : "";
    }
};

EngineHost& host() {
    static EngineHost h;
    return h;
}

// the CMC_World as a script object: CMC_Object(container, element, 0x2713) is this object's base
class WorldObject final : public Object {
public:
    WorldObject(Container* c, const script::CnvElement* e) : Object(c, e->name, 0x2713) {
        host().making = this;
        g_sekDir = c ? c->fileDir() : "";
        w_ = w::getModuleInterface()->resolve(reinterpret_cast<w::Container*>(c),
                                              reinterpret_cast<w::Element*>(const_cast<script::CnvElement*>(e)));
        host().making = nullptr;
    }
    ~WorldObject() override {
        // the scene's unload deletes the object through vt 0 (0x10001170 with 1)
        if (w_) w::CMC_World::deletingDtor(w_, 1);
    }
    bool valid() const { return w_ != nullptr; }
    const w::CMC_World* world() const { return w_; }
    bool ownRunner() const override { return true; }
    std::vector<std::string> signalNames() const override { return w::CMC_World::getBehavioursList(); }
    bool doneFirst() const override { return w_->doneFirst(); }

    Value call(script::Ctx& ctx, const std::string& m, script::Args& a) override {
        if (script::resolveMethod(0, m.c_str()) >= 0) return Object::call(ctx, m, a);
        w::WorldRunner* r = w_->getRunner();
        WorldParams p(a);
        w::Result res = r->run(r->methodId(m), w_, reinterpret_cast<w::Container*>(ctx.cont), p);
        // BLOOMOO_TRACEPHYS: the simulation after each MOVEOBJECTS (world_state_riwc_ric.cpp)
        static const bool tracePhys = std::getenv("BLOOMOO_TRACEPHYS") != nullptr;
        if (tracePhys && dllTraceOn() && script::equalsIgnoreCase(m, "MOVEOBJECTS")) tracePhysWorld();
        if (!res) return {};
        switch (res->kind) {
        case w::Variable::Integer: return Value::ofInt(res->i);
        case w::Variable::Double: return Value::ofDbl(res->d);
        case w::Variable::Bool: return Value::ofBool(res->b);
        }
        return {};
    }

private:
    w::CMC_World* w_ = nullptr;
};

void EngineHost::initializeBehaviours(w::CMC_World*, w::Container* c, w::Element* e) {
    if (making && e) making->initHandlers(cont(c), elem(e));
}

// Sekai's clock: QueryPerformanceFrequency / Counter and timeGetTime on the game's millisecond clock, a counter of
// microseconds
struct GameClock final : riwc::sekai::Clock {
    bool queryPerformanceFrequency(int64_t* f) override {
        *f = 1000000;
        return true;
    }
    void queryPerformanceCounter(int64_t* c) override { *c = (int64_t)g_eng->clock().now() * 1000; }
    uint32_t timeGetTime() override { return g_eng->clock().now(); }
};

// Sekai's fopen(path, "rb") in the current folder: a copy of the packed file
std::FILE* openSek(const char* path) {
    std::string name = path;
    for (char& ch : name)
        if (ch == '\\') ch = '/';
    std::string full = g_sekDir.empty() ? name : g_sekDir + "/" + name;
    auto data = platform::vfs().readPlain(platform::Vfs::normalize(full));
    if (!data) return nullptr;
    std::FILE* f = std::tmpfile();
    if (!f) return nullptr;
    std::fwrite(data->data(), 1, data->size(), f);
    std::rewind(f);
    return f;
}

// 0 not loaded yet, 1 loaded, 2 its LoadLibraryA failed (each later load fails the same way)
int g_worldState = 0;

}  // namespace

// game().registerPlugins: WORLD a module type of the WORLD dll
void registerWorldDll(engine::Engine& eng) {
    g_eng = &eng;
    static GameClock clock;
    riwc::sekai::timeSource() = &clock;
    riwc::sekai::openFile() = openSek;
    eng.registerType("WORLD", 5, [](Container* c, const script::CnvElement* e) -> std::unique_ptr<Object> {
        // resolveEx 0x1009e7f0: no interface (the dll did not load) makes nothing
        if (!w::getModuleInterface()) return nullptr;
        auto o = std::make_unique<WorldObject>(c, e);
        if (!o->valid()) return nullptr;
        return o;
    });
    eng.registerModuleType("WORLD", "WORLD");
}

// CMC_Scene::resolveDLLs 0x1009e610 and CMC_DLLExModuleInterface 0x10066e00 for each DLLS name: only WORLD is a dll
// riwc ships among its DLLS values (ARCADE, NUREK, PIESZO, SAMOCHODZIK, SAMOLOCIK, TUNEL), any other name fails its
// LoadLibraryA and leaves a module with no interface. the first load runs the dll entries (sekai_link.h), later ones
// only count; create(scene) keeps the first CWorld.
// ric (RiC-Patched/PIKLIB8.dll): CMC_Scene::resolveDLLs 0x10096330 hands CMC_DLLExModuleInterface 0x10061c70 the name
// as CWindow::getEXEPath() + the token, and the ctor has no _chdir around LoadLibraryA (riwc's goes to the dll folder
// DAT_10331a44 and back); the '.' test and ".dll" are riwc's. the exe path is the game root here (as sndDLL's,
// engine/snddll_riwc.cpp), where World.dll is, so the same names load. ric's DLLS are WORLD only (Arcade, Barandalf,
// Cat, Miotly, Dragon in Application.def). the dll build the game ships is bound first (GameProfile::worldDllVariant)
void loadModulesWorldDll(engine::SceneBase& s) {
    riwc::sekai::variant() = nullptr;
    w::variant() = nullptr;
    if (engine::game().worldDllVariant) engine::game().worldDllVariant();
    for (const std::string& n : script::tokenize(s.dlls, ",")) {
        std::string file = n;
        if (file.find('.') == std::string::npos) file += ".dll";
        if (!script::equalsIgnoreCase(file, "WORLD.dll")) continue;
        if (g_worldState == 0) g_worldState = w::loadWorldDll() ? 1 : 2;
        if (g_worldState != 1) continue;
        w::create(host(), reinterpret_cast<w::Container*>(static_cast<Container*>(&s)));
    }
}

// save states (world_state_riwc_ric.cpp): what a LINK record's two wrappers stand for, and the wrappers of an
// object. a target that is gone, or whose wrapper was replaced under the record, answers null with gone set
gfx::Drawable* linkedDrawable(const w::GraphicsObject* g) {
    for (auto& [d, wrap] : host().gfx)
        if (wrap.get() == g) return d;
    return nullptr;
}
Object* linkedObject(const w::SignalTarget* t, bool* gone) {
    *gone = false;
    if (!t) return nullptr;
    for (auto& [o, wrap] : host().objs)
        if (wrap.get() == t && Object::alive(wrap->o, wrap->uid)) return o;
    *gone = true;
    return nullptr;
}
w::GraphicsObject* linkGraphics(gfx::Drawable* d) {
    if (!d) return nullptr;
    auto& slot = host().gfx[d];
    if (!slot) slot = std::make_unique<LinkedGfx>(d);
    return slot.get();
}
w::SignalTarget* linkTarget(Object* o) {
    auto& slot = host().objs[o];
    if (!slot || (o && !Object::alive(slot->o, slot->uid))) slot = o ? std::make_unique<LinkedObject>(o) : std::make_unique<LinkedObject>();
    return slot.get();
}
bool worldBeingMade() { return host().making != nullptr; }
void registerWorldObjectType(engine::state::Registry& r) { r.type<WorldObject>("WORLD", 1, engine::state::kObjs); }

const riwc::world::CMC_World* worldOf(const Object* o) {
    auto* wo = dynamic_cast<const WorldObject*>(o);
    return wo ? wo->world() : nullptr;
}

}  // namespace bloomoo::objects

// state/all.cpp's entry
namespace bloomoo::engine::state {
void registerWorldObjectState(Registry& r) { objects::registerWorldObjectType(r); }
}
