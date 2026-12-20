#include "objects/object_state.h"

#include "objects/behaviour.h"
#include "objects/behaviourpairs_riu_risp.h"
#include "engine/state/objectset.h"
#include "objects/container.h"
#include "objects/structure_state.h"
#include "objects/variable.h"

#include <set>

namespace bloomoo::engine::state {

using objects::Object;

std::string StateIo<Object>::handlersText(Ctx& c, const Object& o) {
    std::string t;
    for (auto& key : o.handlerKeyOrder()) {
        t += key + ":";
        if (auto* list = o.handlersFor(key))
            for (auto& h : *list) {
                t += " [" + (h.beh ? h.beh->name() : std::string("-")) + "|" + h.behName + "|" + (h.owner ? h.owner->name() : std::string("-")) + "|" +
                     (h.hasParams ? "p" : "-");
                for (auto& p : h.params) t += "|" + p;
                t += "]";
            }
        t += "\n";
    }
    // a signal the map has and the key table does not (the per game tables keep their own order)
    for (auto& [key, list] : o.handlers_)
        if (!o.handlerKeys_.exists() || t.find(key + ":") == std::string::npos) t += "+" + key + " " + std::to_string(list.size()) + "\n";
    (void)c;
    return t;
}

std::string StateIo<Object>::text(Ctx& c, const Object& o) {
    std::string t = std::to_string(o.type_) + " " + std::to_string(o.cloneCount) + " " + std::to_string(o.isClone) + std::to_string(o.temp) +
                    std::to_string(o.overrideSignals) + std::to_string(o.noSignalList_) + " " + std::to_string(o.tmpBehs_.size()) + " " +
                    std::to_string(o.serialPairs_.size());
    for (auto& f : o.flags_) t += " " + f;
    return t + "\n" + handlersText(c, o);
}

std::string pathFor(Ctx& c, const Object* o, const std::string& what) {
    if (!o) return {};
    auto it = c.index.paths.find(o);
    if (it != c.index.paths.end()) return it->second;
    // a structure's field is in no container: its place names it (objects/structure_state.h)
    if (std::string place = fieldRef(c, o); !place.empty()) return place;
    c.notSerialized(what + ": an object that is in no container of the tree");
    return "?";
}

Object* StateIo<Object>::gone() {
    static char mark[sizeof(void*)];
    return reinterpret_cast<Object*>(static_cast<void*>(mark));
}

void StateIo<Object>::saveHandler(SaveCtx& c, Writer& w, const objects::Handler& h, const std::string& what) {
    // a table that outlives the object (riwc keeps what a scene attached after the scene is gone) holds the pointer
    bool live = h.obj && Object::alive(h.obj, h.objUid);
    w.str(!h.obj ? std::string() : live ? pathFor(c, h.obj, "the behaviour of " + what) : std::string("!"));
    w.flag(h.beh != nullptr);
    w.u32((uint32_t)h.params.size());
    for (auto& p : h.params) w.str(p);
    w.str(pathFor(c, h.owner, "the container that attached " + what));
    w.str(h.behName);
    w.flag(h.hasParams);
}

objects::Handler StateIo<Object>::loadHandler(LoadCtx& c, Reader& r) {
    // (the serials only tell one entry from another while a list changes under its signal: any new numbers do)
    static uint32_t serial = 0x40000000u;
    objects::Handler h;
    std::string obj = r.str();
    bool isBeh = r.flag();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) h.params.push_back(r.str());
    h.owner = dynamic_cast<objects::Container*>(c.object(r.str()));
    h.behName = r.str();
    h.hasParams = r.flag();
    h.serial = ++serial;
    if (obj == "!") {
        h.obj = gone();
        return h;
    }
    h.obj = c.object(obj);
    h.beh = isBeh ? dynamic_cast<objects::Behaviour*>(h.obj) : nullptr;
    h.objUid = h.obj ? h.obj->uid() : 0;
    return h;
}

void StateIo<objects::KeyTable>::save(Writer& w, const objects::KeyTable& t) {
    w.flag(t.made_);
    w.i32(t.n_);
    w.f64(t.lf_);
    w.i32(t.count_);
    w.u32((uint32_t)t.b_.size());
    for (auto& [idx, bucket] : t.b_) {
        w.i32(idx);
        w.u32((uint32_t)bucket.size());
        for (auto& k : bucket) w.str(k);
    }
}

void StateIo<objects::KeyTable>::load(Reader& r, objects::KeyTable& t) {
    t.made_ = r.flag();
    t.n_ = r.i32();
    t.lf_ = r.f64();
    t.count_ = r.i32();
    t.b_.clear();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        auto& bucket = t.b_[r.i32()];
        for (uint32_t k = 0, m = r.u32(); k < m && !r.bad; k++) bucket.push_back(r.str());
    }
}

namespace {
// riu's +0x24 table as it is: the slots, the put order, every pair it ever held and which of them the dll freed
void savePairs(SaveCtx& c, Writer& w, const objects::RiuPairTable& t, const std::string& who) {
    uint32_t used = 0;
    for (char u : t.used) used += u ? 1 : 0;
    w.u32(used);
    for (size_t i = 0; i < t.used.size(); i++)
        if (t.used[i]) {
            w.u32((uint32_t)i);
            w.str(t.keys[i]);
            w.i32(t.vals[i]);
        }
    w.u32((uint32_t)t.order.size());
    for (int v : t.order) w.i32(v);
    w.i32(t.count);
    w.i32(t.cursor);
    w.u32((uint32_t)t.pairs.size());
    for (size_t i = 0; i < t.pairs.size(); i++) {
        StateIo<Object>::saveHandler(c, w, t.pairs[i], who + "'s handler pair " + std::to_string(i));
        w.flag(i < t.freed.size() && t.freed[i]);
    }
}

void loadPairs(LoadCtx& c, Reader& r, objects::RiuPairTable& t) {
    t = objects::RiuPairTable();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        uint32_t slot = r.u32();
        std::string key = r.str();
        int32_t val = r.i32();
        if (slot >= t.used.size()) {
            r.bad = true;
            return;
        }
        t.used[slot] = 1;
        t.keys[slot] = std::move(key);
        t.vals[slot] = val;
    }
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) t.order.push_back(r.i32());
    t.count = r.i32();
    t.cursor = r.i32();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        t.pairs.push_back(StateIo<Object>::loadHandler(c, r));
        t.freed.push_back(r.flag() ? 1 : 0);
    }
}
}

// version 1 (kObjectBlock): the type id, the clone fields, the flags of CMC_Object, the signal flags (+0x34), the
// key table (+0x2c) with its bucket order, every signal's entries in run order, the {...} behaviours' list
// (+0x30), riu's pair table (+0x24: "" none, "=" its own rows, else the path of the object it is shared with,
// the first holder in the tree's order)
void StateIo<Object>::save(SaveCtx& c, Writer& w, const Object& o) {
    w.i32(o.type_);
    w.i32(o.cloneCount);
    w.flag(o.isClone);
    w.flag(o.temp);
    w.flag(o.overrideSignals);
    w.flag(o.noSignalList_);
    w.u32((uint32_t)o.flags_.size());
    for (auto& f : o.flags_) w.str(f);
    StateIo<objects::KeyTable>::save(w, o.handlerKeys_);
    w.u32((uint32_t)o.handlers_.size());
    for (auto& [key, list] : o.handlers_) {
        w.str(key);
        w.u32((uint32_t)list.size());
        for (auto& h : list) saveHandler(c, w, h, o.name() + "'s " + key);
    }
    w.u32((uint32_t)o.tmpBehs_.size());
    for (auto& b : o.tmpBehs_) {
        // the list keeps a behaviour deleted since (~CXVector frees only the array). by its uid, not its address: a
        // later object can sit where it was, and the path of that one would be written
        auto it = Object::alive(b.p, b.uid) ? c.index.paths.find(b.p) : c.index.paths.end();
        w.str(it == c.index.paths.end() ? std::string("!") : it->second);
    }
    if (!o.riuPairs_) w.str("");
    else {
        // clones share their source's table (the shared_ptr): written once, by the first holder
        const Object* first = &o;
        for (auto& [path, x] : c.index.list)
            if (x->riuPairs_ == o.riuPairs_) {
                first = x;
                break;
            }
        if (first == &o) {
            w.str("=");
            savePairs(c, w, *o.riuPairs_, o.name());
        } else w.str(c.pathOf(first));
    }
    // (w1 types) the CXPairs a binary scene's load put into +0x2c: key, behaviour name, params
    w.u32((uint32_t)o.serialPairs_.size());
    for (auto& p : o.serialPairs_) {
        w.str(p.key), w.str(p.behName);
        w.flag(p.hasParams);
        w.u32((uint32_t)p.params.size());
        for (auto& v : p.params) w.str(v);
    }
}

void StateIo<Object>::load(LoadCtx& c, Reader& r, Object& o) {
    int32_t type = r.i32();
    int32_t clones = r.i32();
    bool isClone = r.flag(), temp = r.flag(), over = r.flag(), noList = r.flag();
    std::set<std::string> flags;
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) flags.insert(r.str());
    if (r.bad) return;
    if (type != o.type_) {
        c.why.set(Refusal::GameChanged, "this state has " + c.pathOf(&o) + " as another type than the game");
        return;
    }
    // what the next CLONE names its copies by (the copies themselves are made by OSET)
    o.cloneCount = clones;
    o.isClone = isClone;
    o.temp = temp;
    o.overrideSignals = over;
    o.noSignalList_ = noList;
    o.flags_ = std::move(flags);
    StateIo<objects::KeyTable>::load(r, o.handlerKeys_);
    o.handlers_.clear();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        auto& list = o.handlers_[r.str()];
        for (uint32_t k = 0, m = r.u32(); k < m && !r.bad; k++) list.push_back(loadHandler(c, r));
    }
    o.tmpBehs_.clear();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        std::string path = r.str();
        if (path == "!") o.tmpBehs_.push_back({static_cast<objects::Behaviour*>(gone()), 0});
        else {
            auto* b = dynamic_cast<objects::Behaviour*>(c.object(path));
            o.tmpBehs_.push_back({b, b ? b->uid() : 0});
        }
    }
    std::string pairs = r.str();
    if (pairs.empty()) o.riuPairs_.reset();
    else if (pairs == "=") {
        // (a clone the load made holds its source's start table: this one gets its own rows, the sharers link to it)
        o.riuPairs_ = std::make_shared<objects::RiuPairTable>();
        loadPairs(c, r, *o.riuPairs_);
    } else if (Object* first = c.object(pairs)) {
        // the first holder comes first in the tree's order: its table is loaded
        o.riuPairs_ = first->riuPairs_;
    }
    o.serialPairs_.clear();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        Object::SerialPair p;
        p.key = r.str(), p.behName = r.str();
        p.hasParams = r.flag();
        for (uint32_t k = 0, m = r.u32(); k < m && !r.bad; k++) p.params.push_back(r.str());
        o.serialPairs_.push_back(std::move(p));
    }
}

// the makers of what only a script call makes and no type group owns: @INT / @STRING / @BOOL / @DOUBLE's
// temporaries, @RETURN's __RETURN__ and @LOOP's _I_ are plain variables of their kind in the calling container
void registerObjectModelState(Registry& reg) {
    reg.maker("VARIABLE", [](LoadCtx& c, const std::string& path, const std::vector<uint8_t>& block, uint32_t) -> Object* {
        Place at = placeOf(c, path);
        Reader r(block);
        // the block begins with the value: its kind is the variable's
        script::VType kind = (script::VType)r.i32();
        if (!at.box || r.bad) return nullptr;
        return at.box->adopt(std::make_unique<objects::Variable>(at.box, at.name, kind));
    });
}

namespace {
// Value::var as a text: the object's path or a structure field's place. a set keeps no link to its source, so a
// value names a variable only where it is that variable's own (an ARRAY's ADDTOARRAY element); one that is no
// object of the tree and no field is gone, and nothing can name it
std::string varRef(SaveCtx& c, const Object* var) {
    if (!var) return {};
    if (auto it = c.index.paths.find(var); it != c.index.paths.end()) return it->second;
    std::string ref = fieldRef(c, var);
    if (ref.empty()) c.notSerialized("a value that names a variable which is gone");
    return ref;
}

// a field's place is known only when every record is loaded: a stand-in until the links run
Object* varAt(LoadCtx& c, const std::string& ref) {
    if (ref.find('|') == std::string::npos || c.index.byPath.count(ref)) return c.object(ref);
    c.standIns.push_back({0, ref});
    return reinterpret_cast<Object*>(&c.standIns.back().first);
}
}

void putValue(SaveCtx& c, Writer& w, const script::Value& v) {
    w.i32((int32_t)v.type);
    w.i32(v.i);
    w.f64(v.d);
    w.u8(v.b);
    w.str(v.s);
    w.i32(v.padLen);
    w.i32(v.xcap);
    w.str(varRef(c, v.var));
    if (v.obj || v.lazy || v.flow != script::Flow::None) c.notSerialized("a stored value that names an object or is not calculated yet");
}

script::Value getValue(LoadCtx& c, Reader& r) {
    script::Value v;
    v.type = (script::VType)r.i32();
    v.i = r.i32();
    v.d = r.f64();
    v.b = r.u8();
    v.s = r.str();
    v.padLen = r.i32();
    v.xcap = r.i32();
    v.var = varAt(c, r.str());
    return v;
}

}
