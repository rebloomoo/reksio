// OSET of a save state (state/objectset.h): which objects exist, how each one a script made was made, and every
// container's orders. loaded before any object's fields
#include "engine/state/objectset.h"

#include "engine/game.h"
#include "engine/runtime.h"
#include "objects/collections.h"
#include "objects/container_state.h"
#include "objects/object_state.h"
#include "script/interp.h"

#include <cstdio>
#include <cstdlib>
#include <tuple>

namespace bloomoo::engine::state {

using objects::Container;
using objects::Object;

// the records of VARS and OBJS by path
struct Ahead {
    std::unordered_map<std::string, Record> records;
    // each saved object's own name by its path (a path's "#2" is no part of it)
    std::unordered_map<std::string, std::string> names;
    // what the load made, by uid (an address is used again)
    std::unordered_set<uint64_t> made;
    // the uids of the index as it is now (the last reindex's, or the start's): what a call that makes objects finds
    // new in it is the load's making. kept here, not copied before each call (a copy of the whole index for each of a
    // scene's objects was a third of the object set's load, statefast 2026-11-17)
    std::unordered_set<uint64_t> indexed;
};

namespace {

// how an object the start does not make came to be
enum Origin : uint8_t {
    kPlain = 0,   // the cnv's, or its type's maker knows
    kClone = 1,   // CMC_Object::clone: NAME_N beside NAME
    kLoaded = 2,  // CNVLOADER^LOAD's group, named like its file; the file's objects come with it
};

struct Entry {
    std::string path, name, type, box;
    uint8_t origin = kPlain;
    int32_t madeTemps = -1;
};

void readAhead(LoadCtx& c) {
    c.ahead = std::make_shared<Ahead>();
    const Registry& reg = Registry::get();
    for (uint32_t tag : {kVars, kObjs}) {
        const Section* s = c.file ? c.file->find(tag) : nullptr;
        if (!s) continue;
        std::vector<uint8_t> data = s->data;
        Refusal why;
        if (!reg.migrate(Registry::sectionKey(tag), tagName(tag) + " part", s->version, reg.findSection(tag)->version, data, why)) continue;
        Reader r(data);
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            Record rec;
            rec.section = tag;
            rec.path = r.str();
            rec.type = r.str();
            rec.version = r.u32();
            rec.base = r.bytes();
            rec.own = r.bytes();
            if (r.bad) break;
            // the type's block as this build reads it (the section's own load says why when it cannot be)
            const TypeIo* t = reg.typeNamed(rec.type);
            if (!t || !reg.migrate(Registry::typeKey(rec.type), rec.type, rec.version, t->version, rec.own, why)) continue;
            rec.version = t->version;
            std::string path = rec.path;
            c.ahead->records[path] = std::move(rec);
        }
    }
}

// the index again after a call that made or freed objects. marks: what was not in it before is the load's making
void reindex(LoadCtx& c, bool marks) {
    c.index.build(c.rt);
    c.made.clear();
    std::unordered_set<uint64_t> now;
    now.reserve(c.index.list.size());
    for (auto& [path, o] : c.index.list) {
        now.insert(o->uid());
        if (marks && !c.ahead->indexed.count(o->uid())) c.ahead->made.insert(o->uid());
        if (c.ahead->made.count(o->uid())) c.made.insert(o);
    }
    c.ahead->indexed = std::move(now);
}

// whether anything was made or freed since, and what was there
// (what was in the index before the call is Ahead::indexed: the index changes only by reindex while the set loads)
struct Watch {
    explicit Watch(LoadCtx& c, bool marks = true) : c(c), marks(marks) {}
    LoadCtx& c;
    bool marks;
    uint64_t uid = Object::lastUid();
    size_t live = Object::liveCount();
    bool changed() const { return uid != Object::lastUid() || live != Object::liveCount(); }
    // the index again when something was; what is new is the load's making
    bool settle() {
        if (!changed()) return false;
        reindex(c, marks);
        return true;
    }
};

// CMC_Object::clone's copy under the saved name: the source is the object named like it without the last "_N"
Object* makeClone(LoadCtx& c, const Entry& e) {
    Place at = placeOf(c, e.path);
    size_t cut = at.name.rfind('_');
    if (!at.box || cut == std::string::npos) return nullptr;
    Object* src = at.box->getLocal(at.name.substr(0, cut));
    return src ? src->cloneAs(&at.name) : nullptr;
}

// a clone made with the index left as it was (magicload 2026-11-19: ric MAGIC's 2000 spell clones each built the whole
// index again, 2.7 s of a 3.1 s load). only one whose place in a new index is known without building it:
//   before  the saved path is its container's path and its own name, and the container lists nothing of that name
//           (walk gives the name no "#N" then); the source says it is in that container and is no container itself
//           and holds no objects of its own (TypeIo::inner)
//   after   one object more and none freed, it is the container's last, under the saved name
// then a new index is the old one and this path, nothing else moves. what the index is read for until the round's
// reindex is the containers' paths (placeOf: none is new, a clone that is a container is never left) and whether a
// path is there (the paths left are kept beside it)
enum Cloned { kNotTried, kNothing, kLeft, kMade };
Cloned cloneAhead(LoadCtx& c, const Entry& e) {
    Place at = placeOf(c, e.path);
    size_t cut = at.name.rfind('_'), slash = e.path.rfind('/');
    if (!at.box || cut == std::string::npos || slash == std::string::npos || e.path.compare(slash + 1, std::string::npos, at.name) != 0) return kNotTried;
    Object* src = at.box->getLocal(at.name.substr(0, cut));
    if (!src || src->container() != at.box || dynamic_cast<Container*>(src)) return kNotTried;
    const TypeIo* t = Registry::get().typeOf(*src);
    if (!t || t->inner) return kNotTried;
    for (Object* o : at.box->objects())
        if (o && o->name() == at.name) return kNotTried;
    uint64_t uid = Object::lastUid();
    size_t live = Object::liveCount();
    Object* made = src->cloneAs(&at.name);
    // (no copy: a type without one, nothing to index)
    if (uid == Object::lastUid() && live == Object::liveCount()) return kNothing;
    const TypeIo* mt = made ? Registry::get().typeOf(*made) : nullptr;
    bool one = Object::lastUid() == uid + 1 && Object::liveCount() == live + 1 && made && made != src && !at.box->objects().empty() &&
               at.box->objects().back() == made && made->name() == at.name && !dynamic_cast<Container*>(made) && mt && !mt->inner;
    return one ? kLeft : kMade;
}

// CMC_CNVLoader::load of the file again, at the temp_N counter of then
Object* makeLoaded(LoadCtx& c, const Entry& e) {
    Place at = placeOf(c, e.path);
    if (!at.box || at.box->getLocal(at.name)) return nullptr;
    int counter = script::tempIds();
    script::setTempIds(e.madeTemps);
    if (auto f = game().cnvLoaderLoad) f(at.box, at.name);
    else objects::cnvLoaderLoad(at.box, at.name);
    script::setTempIds(counter);
    return at.box->getLocal(at.name);
}

void saveSet(SaveCtx& c, Writer& w) {
    w.u32((uint32_t)c.index.list.size());
    std::vector<std::pair<const std::string*, const Container*>> boxes;
    for (auto& [path, o] : c.index.list) {
        const TypeIo* t = Registry::get().typeOf(*o);
        w.str(path);
        w.str(o->name());
        w.str(t ? t->name : objects::typeToString(o->type()));
        // the container the object says it is in (+0x3c): not always the one that lists it
        auto box = c.index.paths.find(o->container());
        w.str(box == c.index.paths.end() ? std::string() : box->second);
        w.u8(o->isClone ? kClone : o->type() == objects::TGroup && o->madeTemps >= 0 ? kLoaded : kPlain);
        w.i32(o->madeTemps);
        if (auto* b = dynamic_cast<const Container*>(o)) boxes.push_back({&path, b});
    }
    w.u32((uint32_t)boxes.size());
    for (auto& [path, box] : boxes) {
        w.str(*path);
        StateIo<Container>::save(c, w, *box);
    }
}

void loadSet(LoadCtx& c, Reader& r) {
    const Registry& reg = Registry::get();
    readAhead(c);
    for (auto& [path, o] : c.index.list) c.ahead->indexed.insert(o->uid());
    std::vector<Entry> saved;
    std::unordered_set<std::string> has;
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        Entry e;
        e.path = r.str();
        e.name = r.str();
        e.type = r.str();
        e.box = r.str();
        e.origin = r.u8();
        e.madeTemps = r.i32();
        has.insert(e.path);
        c.ahead->names[e.path] = e.name;
        saved.push_back(std::move(e));
    }
    if (r.bad) return;
    auto recordFor = [&](const std::string& path, const TypeIo* t) -> const Record* {
        const Record* rec = recordOf(c, path);
        return rec && t && rec->type == t->name ? rec : nullptr;
    };

    // 1. what the start's objects made in the tree another way than the saved ones goes first
    // (an unshape frees objects of the list: each is asked by its uid whether it is still there)
    {
        std::vector<std::tuple<std::string, Object*, uint64_t>> all;
        for (auto& [path, o] : c.index.list) all.push_back({path, o, o->uid()});
        Watch watch(c, false);
        for (auto& [path, o, uid] : all) {
            if (!Object::alive(o, uid)) continue;
            const TypeIo* t = reg.typeOf(*o);
            if (!t || !t->unshape) continue;
            const Record* rec = recordFor(path, t);
            t->unshape(c, *o, rec ? &rec->own : nullptr, rec ? rec->version : 0);
        }
        watch.settle();
    }

    // 2. made again in the saved order, round after round while a round makes something
    // (w6 sweep riu risp) the clones and the CNVLOADER files first, a type's maker only when none of those can be
    // made, and one at a time: a file's objects stand before its group in the saved order, and a maker of their type
    // (@CREATE's bare ANIMO, IMAGE, SOUND) must not make them in the file's place (riu S44_511_PODKOP's CNV_1.CNV)
    for (bool progress = true; progress;) {
        progress = false;
        // the clones made since the last reindex and left out of the index (cloneAhead), by path
        std::unordered_set<std::string> left;
        auto settleLeft = [&] {
            if (left.empty()) return;
            reindex(c, true);
            left.clear();
        };
        for (auto& e : saved) {
            if (e.origin == kPlain || left.count(e.path) || c.index.byPath.count(e.path)) continue;
            if (e.origin == kClone) {
                Cloned how = cloneAhead(c, e);
                if (how == kLeft) {
                    left.insert(e.path);
                    progress = true;
                    continue;
                }
                if (how == kNothing) continue;
                if (how == kMade) {
                    reindex(c, true);
                    left.clear();
                    progress = true;
                    continue;
                }
            }
            // as before, on an index that is whole
            settleLeft();
            if (c.index.byPath.count(e.path)) continue;
            Watch watch(c);
            if (e.origin == kClone) makeClone(c, e);
            else makeLoaded(c, e);
            progress = watch.settle() || progress;
        }
        settleLeft();
        if (progress) continue;
        for (auto& e : saved) {
            if (c.index.byPath.count(e.path)) continue;
            const TypeIo* t = reg.typeNamed(e.type);
            const Record* rec = recordFor(e.path, t);
            if (!t || !t->make || !rec) continue;
            Watch watch(c);
            t->make(c, e.path, rec->own, rec->version);
            if (watch.settle()) {
                progress = true;
                break;
            }
        }
    }

    // 3. removed: from the end, so what a container holds goes before it. (on changed game data an object the state
    // does not have is one the changed scripts make new: it stays)
    auto removeGone = [&] {
        if (c.dataChanged) return;
        for (bool again = true; again && c.ok();) {
            again = false;
            for (size_t i = c.index.list.size(); i-- > 0;) {
                auto [path, o] = c.index.list[i];
                if (has.count(path)) continue;
                const TypeIo* t = reg.typeOf(*o);
                std::string what = "an object removed at run time (" + (t ? t->name : objects::typeToString(o->type())) + ": " + path + ")";
                Watch watch(c, false);
                if (!(t && t->remove ? t->remove(c, *o) : dropObject(c, *o)) || !watch.settle()) {
                    c.notSerialized(what);
                    return;
                }
                again = true;
                break;
            }
        }
    };
    removeGone();
    if (!c.ok()) return;

    // 4. the container each object says it is in, then each object's own makings, in the saved order
    for (auto& e : saved) {
        auto it = c.index.byPath.find(e.path);
        if (it == c.index.byPath.end()) continue;
        auto box = c.index.byPath.find(e.box);
        if (!e.box.empty() && box != c.index.byPath.end())
            if (auto* b = dynamic_cast<Container*>(box->second); b && b != it->second->container()) StateIo<Container>::setContainer(*it->second, b);
    }
    for (auto& e : saved) {
        auto it = c.index.byPath.find(e.path);
        if (it == c.index.byPath.end()) continue;
        const TypeIo* t = reg.typeOf(*it->second);
        const Record* rec = recordFor(e.path, t);
        if (!t || !t->shape || !rec) continue;
        Watch watch(c);
        t->shape(c, *it->second, rec->own, rec->version);
        watch.settle();
    }
    removeGone();
    if (!c.ok()) return;

    // what is still not there has no maker (VARS / OBJS name each one); the orders need every object. on changed
    // game data the containers keep the order the changed scripts gave them (what the state has and they no longer
    // make is passed over by VARS / OBJS too)
    bool all = true;
    for (auto& e : saved) all = all && c.index.byPath.count(e.path);
    if (!all || c.dataChanged) {
        for (auto& e : saved)
            if (!c.index.byPath.count(e.path) && !recordOf(c, e.path)) c.notSerialized("an object made at run time (" + e.type + ": " + e.path + ")");
        r.at = r.size;
        return;
    }

    // 5. every container's vector, name table and slot table as saved
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad && c.ok(); i++) {
        auto* box = dynamic_cast<Container*>(c.object(r.str()));
        if (!box) {
            r.bad = true;
            break;
        }
        StateIo<Container>::load(c, r, *box);
    }
    // (the paths count a name's objects in the vector's order: the same objects, but the index is of the new order)
    reindex(c, false);
}

}

Place placeOf(LoadCtx& c, const std::string& path) {
    Place at;
    size_t cut = path.rfind('/');
    if (cut == std::string::npos) return at;
    auto it = c.index.byPath.find(path.substr(0, cut));
    if (it != c.index.byPath.end()) at.box = dynamic_cast<Container*>(it->second);
    at.name = path.substr(cut + 1);
    auto name = c.ahead ? c.ahead->names.find(path) : decltype(c.ahead->names.end()){};
    if (c.ahead && name != c.ahead->names.end()) at.name = name->second;
    else if (size_t n = at.name.rfind('#'); n != std::string::npos) at.name.resize(n);
    return at;
}

bool dropObject(LoadCtx& c, Object& o) {
    std::vector<std::unique_ptr<Object>> owned;
    for (auto& [path, x] : c.index.list)
        if (auto* box = dynamic_cast<Container*>(x); box && x != &o)
            while (box->contains(&o)) owned.push_back(box->removeObject(&o));
    return true;
}

const Record* recordOf(LoadCtx& c, const std::string& path) {
    if (!c.ahead) return nullptr;
    auto it = c.ahead->records.find(path);
    return it == c.ahead->records.end() ? nullptr : &it->second;
}

void registerObjectSet(Registry& reg) {
    SectionIo s;
    s.tag = tagOf("OSET");
    s.version = 1;
    s.save = saveSet;
    s.load = loadSet;
    reg.section(std::move(s));
}

}
