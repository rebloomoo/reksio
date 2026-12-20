#include "engine/state/registry.h"

#include <cstdio>
#include <cstdlib>

#include "engine/runtime.h"
#include "objects/container.h"

#include <set>

namespace bloomoo::engine::state {

Registry& Registry::get() {
    static Registry* r = [] {
        auto* x = new Registry();
        registerAll(*x);
        return x;
    }();
    return *r;
}

void Registry::section(SectionIo s) { sections_.push_back(std::move(s)); }
void Registry::migrateSection(uint32_t tag, uint32_t from, Migration m) { migrations_[{sectionKey(tag), from}] = std::move(m); }
void Registry::addType(std::type_index t, TypeIo io) {
    // a class has one StateIo: a second one is the same template defined twice, of which each build links either
    if (types_.count(t)) {
        std::fprintf(stderr, "state: %s is registered twice\n", io.name.c_str());
        std::abort();
    }
    types_[t] = std::move(io);
}
void Registry::migrateType(const std::string& name, uint32_t from, Migration m) { migrations_[{typeKey(name), from}] = std::move(m); }
void Registry::maker(const std::string& name, decltype(TypeIo::make) make) {
    for (auto& [k, t] : types_)
        if (t.name == name) t.make = make;
}
void Registry::remover(const std::string& name, decltype(TypeIo::remove) remove) {
    for (auto& [k, t] : types_)
        if (t.name == name) t.remove = remove;
}
void Registry::shaper(const std::string& name, decltype(TypeIo::shape) shape) {
    for (auto& [k, t] : types_)
        if (t.name == name) t.shape = shape;
}
void Registry::unshaper(const std::string& name, decltype(TypeIo::unshape) unshape) {
    for (auto& [k, t] : types_)
        if (t.name == name) t.unshape = unshape;
}
void Registry::inner(const std::string& name, decltype(TypeIo::inner) inner) {
    for (auto& [k, t] : types_)
        if (t.name == name) t.inner = inner;
}
void Registry::game(GameIo g) { games_.push_back(std::move(g)); }
void Registry::migrateGame(const std::string& name, uint32_t from, Migration m) { migrations_[{gameKey(name), from}] = std::move(m); }

const SectionIo* Registry::findSection(uint32_t tag) const {
    for (auto& s : sections_)
        if (s.tag == tag) return &s;
    return nullptr;
}

const TypeIo* Registry::typeOf(const objects::Object& o) const {
    auto it = types_.find(std::type_index(typeid(o)));
    return it == types_.end() ? nullptr : &it->second;
}

const TypeIo* Registry::typeNamed(const std::string& name) const {
    for (auto& [k, t] : types_)
        if (t.name == name) return &t;
    return nullptr;
}

bool Registry::migrate(const std::string& key, const std::string& what, uint32_t from, uint32_t to, std::vector<uint8_t>& data, Refusal& why) const {
    if (from == 0) return why.set(Refusal::Corrupt, "the state is damaged: " + what + " has no version");
    if (from > to)
        return why.set(Refusal::Newer, "this state's " + what + " is of version " + std::to_string(from) + ", newer than this build's " + std::to_string(to));
    for (uint32_t v = from; v < to; v++) {
        auto it = migrations_.find({key, v});
        if (it == migrations_.end())
            return why.set(Refusal::Newer, "this state's " + what + " is of version " + std::to_string(v) + ", which this build can no longer read");
        Reader old(data);
        Writer out;
        it->second(old, out, why);
        if (why) return false;
        if (old.bad) return why.set(Refusal::Corrupt, "the state is cut short: " + what);
        data = std::move(out.b);
    }
    return true;
}

namespace {
void walk(ObjectIndex& ix, const std::string& path, objects::Container* c, std::set<const objects::Object*>& seen) {
    std::map<std::string, int> names;
    for (objects::Object* o : c->objects()) {
        if (!o || !seen.insert(o).second) continue;
        int n = ++names[o->name()];
        std::string p = path + "/" + o->name() + (n > 1 ? "#" + std::to_string(n) : std::string());
        ix.list.push_back({p, o});
        ix.paths[o] = p;
        ix.byPath[p] = o;
        if (gfx::Drawable* d = c->getGraphicsObject(o->name())) ix.drawables.insert({d, p});
        if (auto* sub = dynamic_cast<objects::Container*>(o)) walk(ix, p, sub, seen);
    }
}

// the scene tree first, each scene under its episode whatever tables it sits in (a scene's own table holds its
// episode and the application too): APP, APP/EPISODE, APP/EPISODE/SCENE
void tree(ObjectIndex& ix, const std::string& path, SceneBase* s, std::set<const objects::Object*>& seen,
          std::vector<std::pair<std::string, SceneBase*>>& nodes) {
    if (!seen.insert(s).second) return;
    ix.list.push_back({path, s});
    ix.paths[s] = path;
    ix.byPath[path] = s;
    nodes.push_back({path, s});
    std::map<std::string, int> names;
    for (SceneBase* sub : s->subs) {
        int n = ++names[sub->name()];
        tree(ix, path + "/" + sub->name() + (n > 1 ? "#" + std::to_string(n) : std::string()), sub, seen, nodes);
    }
}
}

void ObjectIndex::build(Runtime& rt) {
    list.clear();
    paths.clear();
    byPath.clear();
    drawables.clear();
    asDrawable.clear();
    asHeld.clear();
    drawableLookups = false;
    SceneBase* app = rt.app();
    if (!app) return;
    std::set<const objects::Object*> seen;
    std::vector<std::pair<std::string, SceneBase*>> nodes;
    tree(*this, app->name(), app, seen, nodes);
    for (auto& [path, s] : nodes) walk(*this, path, s, seen);
    // what an object holds itself (g1b object model: TypeIo::inner): named, not listed
    const Registry& reg = Registry::get();
    std::vector<std::pair<std::string, objects::Object*>> held;
    for (auto& [path, o] : list) {
        const TypeIo* t = reg.typeOf(*o);
        if (!t || !t->inner) continue;
        held.clear();
        t->inner(*o, held);
        for (auto& [name, x] : held)
            if (x && paths.insert({x, path + "/" + name}).second) byPath[path + "/" + name] = x;
    }
}

void Ctx::notSerialized(const std::string& what) {
    if (dataChanged) return;
    missing.push_back(what);
    why.set(Refusal::NotSerialized, "not yet serialized: " + what);
}

std::string Ctx::pathOf(const objects::Object* o) {
    if (!o) return {};
    auto it = index.paths.find(o);
    if (it != index.paths.end()) return it->second;
    // (it may be freed: only its address is looked at)
    notSerialized("a pointer to an object outside the scene tree");
    return "?";
}

std::string Ctx::pathOfDrawable(const gfx::Drawable* d) {
    if (!d) return {};
    auto it = index.drawables.find(d);
    return it == index.drawables.end() ? "?" : it->second;
}

objects::Object* LoadCtx::object(const std::string& path) {
    if (path.empty()) return nullptr;
    auto it = index.byPath.find(path);
    if (it != index.byPath.end()) return it->second;
    why.set(Refusal::GameChanged, "this state names " + path + ", which the game no longer has");
    return nullptr;
}

void LoadCtx::sameAsStart(const std::string& what, const std::string& saved, const std::string& fresh) {
    if (saved != fresh) notSerialized(what);
}

}
