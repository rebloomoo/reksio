// CMC_Sequence in a save state (engine/state/registry.h, objects/sequence_state.h). the tree is made from its .seq
// by the start (Sequence::init loads it whether scripts run or not; risp's constructor does): the state holds what
// playing changed in it, per node, and the links a node has to things outside the tree, as names.
//
// SEQUENCE, version 1: str FILENAME (+0x54), flag loaded (+0x50 set), u32 trees (the one it holds, then the ones an init loaded over), per tree:
// then the tree: u32 nodes, i32 the root's place, and per node in pool order:
//   u8 type (7 sequence, 5 speaking, 6 animo event, 1 sound), str name,
//   str parameter (+0x3c), str last event (+0x5c), u32 events + {str name, str value}, i32 volume, pan, frequency
//   (+0x6c / +0x70 / +0x74), flag visible (+0x58), flag playing, flag paused (+0x1c),
//   str the group that observes it (+0x80, "" none), flag the CMC_Sequence listens (+0x7c),
//   7: i32 current (+0x8c), i32 counter (+0x20), i32 its place in the animation manager, flag due, u32 last step tick
//   5: str animation (+0x90), str scene ANIMO (+0xa0), u32 + str the animations still observed, str sound (+0x8c),
//      flag sound started (+0x99), flag finishing (+0x9a), flag it observes its animation
//   6: str animation (+0x8c), str scene ANIMO (+0x90), i32 event (+0x88), flag it observes its animation
//   1: str the CSound4
// a group's entry in the animation manager is kept here (the manager's other entries are the ANIMO part's).
//
// the unit's part (UNIT, version 1): the default unit's CResourcesManager and CRandomPlayable:
//   u32 resources + {str name, u8 kind, i32 use count, for a file animation: u32 version, u32 length + its block},
//   flag a CRandomPlayable, flag made by the unit, u32 PLAYRAND entries + {str animation, f64 per minute (+0x20),
//   i32 repeats (+0x28), str name (+0x38), i32 countdown (+0x2c), i32 target (+0x30), i32 played (+0x34)}
#include "objects/sequence_state.h"

#include "engine/game.h"
#include "engine/runtime.h"
#include "engine/sound_state.h"
#include "engine/state/pixels.h"
#include "objects/animo.h"
#include "objects/gfx_state.h"
#include "objects/object_state.h"
#include "objects/sound.h"

namespace bloomoo::engine::state {

using objects::Animo;
using objects::SeqAnimoEvent;
using objects::SeqGroup;
using objects::SeqNode;
using objects::SeqSpeaking;
using objects::SeqTree;
using objects::SeqWav;
using objects::Sequence;
using objects::UnitResources;

namespace {
struct NodeNames {
    std::unordered_map<const SeqNode*, std::string> names;
    std::unordered_map<std::string, SeqNode*> byName;
    std::unordered_map<const void*, SeqNode*> byKey;
};
const char* const kScratch = "sequence nodes";

PlainAnimoIo& plainAnimo() {
    static PlainAnimoIo io;
    return io;
}
}

void setPlainAnimoIo(PlainAnimoIo io) { plainAnimo() = std::move(io); }

template <>
struct StateIo<Sequence> {
    static void eachTree(Ctx& c, const std::function<void(const std::string&, Sequence&, int, SeqTree&)>& fn) {
        for (auto& [path, o] : c.index.list)
            if (auto* s = dynamic_cast<Sequence*>(o)) {
                fn(path, *s, 0, s->tree_);
                for (size_t i = 0; i < s->leaked_.size(); i++) fn(path, *s, (int)i + 1, s->leaked_[i]);
            }
    }

    static NodeNames& nodes(Ctx& c) {
        auto& slot = c.scratch[kScratch];
        if (slot) return *std::static_pointer_cast<NodeNames>(slot);
        auto n = std::make_shared<NodeNames>();
        slot = n;
        eachTree(c, [&](const std::string& path, Sequence&, int t, SeqTree& tree) {
            for (size_t i = 0; i < tree.pool.size(); i++) {
                SeqNode* node = tree.pool[i].get();
                std::string name = "Q:" + path + ":" + std::to_string(t) + ":" + std::to_string(i);
                n->names[node] = name;
                n->byName[name] = node;
                n->byKey[dynamic_cast<const void*>(node)] = node;
            }
        });
        return *n;
    }

    // the players the trees hold that the resources and the SOUND objects do not
    static void playerNames(Ctx& c, PlayerNames& n) {
        eachTree(c, [&](const std::string& path, Sequence&, int t, SeqTree& tree) {
            if (!tree.res) return;
            for (size_t i = 0; i < tree.res->held.size(); i++)
                for (SoundPlayer* p : c.rt.sounds().list())
                    if (p == tree.res->held[i].get()) n.add(p, "Q:" + path + ":" + std::to_string(t) + ":" + std::to_string(i));
        });
    }

    static bool notifier(LoadCtx& c, const std::string& name, SoundPlayer& p, const void*& key, std::function<void(int)>& fn) {
        if (name.compare(0, 2, "Q:") != 0) return false;
        auto& n = nodes(c);
        auto it = n.byName.find(name);
        if (it == n.byName.end()) return false;
        SeqNode* node = it->second;
        key = dynamic_cast<const void*>(node);
        if (auto* w = dynamic_cast<SeqWav*>(node)) fn = w->notifier();
        else if (auto* s = dynamic_cast<SeqSpeaking*>(node)) fn = game().seqOps ? s->soundNotifierRiu(&p) : s->soundNotifier();
        // riu's group takes a CSound4 child's list over with nothing to call (startRiu)
        else if (dynamic_cast<SeqGroup*>(node)) fn = nullptr;
        else return false;
        return true;
    }

    static int place(Ctx& c, const SeqGroup& g) {
        auto& list = c.rt.anims().entries();
        for (size_t i = 0; i < list.size(); i++)
            if (list[i]->playable == &g) return (int)i;
        return -1;
    }

    static void saveNode(SaveCtx& c, Writer& w, const SeqNode& n) {
        w.u8((uint8_t)n.type());
        w.str(n.name);
        w.str(n.parameter), w.str(n.lastEvent);
        w.u32((uint32_t)n.events.size());
        for (auto& e : n.events) w.str(e.first), w.str(e.second);
        w.i32(n.volumeCb), w.i32(n.panCb), w.i32(n.freq);
        w.flag(n.visibleFlag), w.flag(n.playingFlag), w.flag(n.paused);
        w.str(n.observer ? seqNodeName(c, n.observerOf) : std::string());
        w.flag((bool)n.sequence);
        if (auto* g = dynamic_cast<const SeqGroup*>(&n)) {
            w.i32(g->current), w.i32(g->counter);
            int at = place(c, *g);
            w.i32(at);
            w.flag(at >= 0 && c.rt.anims().entries()[(size_t)at]->due);
            w.u32(at >= 0 ? c.rt.anims().entries()[(size_t)at]->tick : 0);
        } else if (auto* s = dynamic_cast<const SeqSpeaking*>(&n)) {
            w.str(animoRef(c, s->animo_)), w.str(animoRef(c, s->sceneAnimo_));
            w.u32((uint32_t)s->stillObserved_.size());
            for (Animo* a : s->stillObserved_) w.str(animoRef(c, a));
            w.str(playerName(c, s->sound_));
            w.flag(s->soundStarted_), w.flag(s->finishing_);
            w.flag(s->animo_ && s->animo_->hasObserver(s));
        } else if (auto* e = dynamic_cast<const SeqAnimoEvent*>(&n)) {
            w.str(animoRef(c, e->animo)), w.str(animoRef(c, e->owner));
            w.i32(e->event);
            w.flag(e->animo && e->animo->hasObserver(e));
        } else if (auto* v = dynamic_cast<const SeqWav*>(&n)) {
            w.str(playerName(c, v->player));
        }
    }

    static void loadNode(LoadCtx& c, Reader& r, SeqNode& n, const std::string& what) {
        uint8_t type = r.u8();
        std::string name = r.str();
        if (r.bad) return;
        if (type != n.type() || name != n.name) {
            c.why.set(Refusal::GameChanged, "this state has " + what + " as " + name + ", which the sequence's file no longer makes there");
            return;
        }
        n.parameter = r.str(), n.lastEvent = r.str();
        uint32_t events = r.u32();
        for (uint32_t i = 0; i < events && !r.bad; i++) {
            std::string key = r.str(), value = r.str();
            if (i >= n.events.size() || n.events[i].first != key) {
                c.why.set(Refusal::GameChanged, "this state has " + what + " with the event " + key + ", which the sequence's file no longer gives it");
                return;
            }
            n.events[i].second = value;
        }
        n.volumeCb = r.i32(), n.panCb = r.i32(), n.freq = r.i32();
        n.visibleFlag = r.flag(), n.playingFlag = r.flag(), n.paused = r.flag();
        std::string observer = r.str();
        bool listens = r.flag();
        if (r.bad) return;
        n.observer = nullptr;
        n.observerOf = nullptr;
        if (!observer.empty()) {
            auto* g = dynamic_cast<SeqGroup*>(seqNodeNamed(c, observer));
            if (!g) return;
            g->observe(&n);
        }
        if (!listens) n.sequence = nullptr;
        else if (!n.sequence) c.notSerialized("a sequence node its CMC_Sequence listens to and the start's does not (" + what + ")");
        if (auto* g = dynamic_cast<SeqGroup*>(&n)) {
            g->current = r.i32(), g->counter = r.i32();
            int at = r.i32();
            bool due = r.flag();
            uint32_t tick = r.u32();
            // the entry's place among the manager's is ANIM's (g2 graphics: the whole order, by names); here the
            // entry the start made gets its fields. one the start did not make refuses there
            (void)at;
            if (int now = place(c, *g); now >= 0) {
                c.rt.anims().entries()[(size_t)now]->due = due;
                c.rt.anims().entries()[(size_t)now]->tick = tick;
            } else if (at >= 0) {
                c.notSerialized("the animation manager's order as the sequences' loads left it (" + what + ")");
                return;
            }
        } else if (auto* s = dynamic_cast<SeqSpeaking*>(&n)) {
            std::string animo = r.str(), scene = r.str();
            if (scene != animoRef(c, s->sceneAnimo_)) {
                c.notSerialized("a speaking node whose scene ANIMO is not the start's (" + what + ")");
                return;
            }
            std::vector<std::string> still;
            for (uint32_t i = 0, k = r.u32(); i < k && !r.bad; i++) still.push_back(r.str());
            s->sound_ = playerNamed(c, r.str());
            s->soundStarted_ = r.flag(), s->finishing_ = r.flag();
            bool observes = r.flag();
            // (an animation can be a player a later ANIMO record makes: w9 sweep ric)
            LoadCtx* cp = &c;
            later(c, [cp, s, animo, still, observes] {
                s->animo_ = animoByRef(*cp, animo);
                s->stillObserved_.clear();
                for (auto& ref : still)
                    if (Animo* a = animoByRef(*cp, ref)) s->stillObserved_.push_back(a);
                observe(observes, s->animo_, s, [&] { return game().seqOps ? s->animoObserverRiu(s->animo_) : s->animoObserver(); });
            });
        } else if (auto* e = dynamic_cast<SeqAnimoEvent*>(&n)) {
            std::string animo = r.str(), owner = r.str();
            if (owner != animoRef(c, e->owner)) {
                c.notSerialized("a sequence's animation node whose scene ANIMO is not the start's (" + what + ")");
                return;
            }
            e->event = r.i32();
            bool observes = r.flag();
            LoadCtx* cp = &c;
            later(c, [cp, e, animo, observes] {
                e->animo = animoByRef(*cp, animo);
                observe(observes, e->animo, e, [&] { return e->animoObserver(); });
            });
        } else if (auto* v = dynamic_cast<SeqWav*>(&n)) {
            if (r.str() != playerName(c, v->player)) c.notSerialized("a sequence's sound node whose CSound4 is not the start's (" + what + ")");
        }
    }

    // the node in its animation's observer list or not, as saved. the list's order with other observers is the
    // animation's own state
    static void observe(bool saved, Animo* a, const void* key, const std::function<std::function<void(int)>()>& fn) {
        if (!a) return;
        bool has = a->hasObserver(key);
        if (saved && !has) a->addObserver(key, fn());
        else if (!saved && has) a->removeObserver(key);
    }

    // (w1 types) the tree it holds, then the ones an init loaded over (Sequence::leaked_), which play on and are
    // heard: each as its node count, its root's place and its nodes
    static void save(SaveCtx& c, Writer& w, const Sequence& o) {
        w.str(o.file_);
        w.flag(o.loaded_);
        w.u32(1 + (uint32_t)o.leaked_.size());
        for (size_t k = 0; k <= o.leaked_.size(); k++) {
            const SeqTree& t = k ? o.leaked_[k - 1] : o.tree_;
            w.u32((uint32_t)t.pool.size());
            int root = -1;
            for (size_t i = 0; i < t.pool.size(); i++)
                if (t.pool[i].get() == t.root) root = (int)i;
            w.i32(root);
            for (auto& n : t.pool) saveNode(c, w, *n);
        }
    }

    static void load(LoadCtx& c, Reader& r, Sequence& o) {
        std::string path = c.pathOf(&o);
        std::string file = r.str();
        bool loaded = r.flag();
        uint32_t trees = r.u32();
        if (r.bad) return;
        if (file != o.file_) {
            c.notSerialized("a SEQUENCE with another file than its start's (" + path + ")");
            return;
        }
        // a tree loaded over: the init again, as the script's second one (no ONINIT runs in a load), which leaves
        // the older tree where it is
        while (o.loaded_ && o.leaked_.size() + 1 < trees && trees < 64) {
            size_t was = o.leaked_.size();
            o.init();
            c.scratch.erase(kScratch);
            forgetPlayerNames(c);
            if (o.leaked_.size() == was) break;
        }
        if (o.leaked_.size() + 1 != trees) {
            c.notSerialized("a SEQUENCE whose trees are not the ones its inits load (" + path + ": " + std::to_string(trees) + " saved, " +
                            std::to_string(o.leaked_.size() + 1) + " after the start)");
            return;
        }
        for (uint32_t k = 0; k < trees && c.ok() && !r.bad; k++) {
            SeqTree& t = k ? o.leaked_[k - 1] : o.tree_;
            uint32_t count = r.u32();
            int root = r.i32();
            if (r.bad) return;
            if (k == 0 && count == 0 && !t.pool.empty()) {
                // CMC_Sequence::done let the tree go (a scene left)
                t = SeqTree{};
                c.scratch.erase(kScratch);
                forgetPlayerNames(c);
            }
            if (count != t.pool.size()) {
                c.notSerialized("a SEQUENCE whose tree is not the one its start loads (" + path + ": " + std::to_string(count) + " nodes saved, " +
                                std::to_string(t.pool.size()) + " after the start)");
                return;
            }
            int fresh = -1;
            for (size_t i = 0; i < t.pool.size(); i++)
                if (t.pool[i].get() == t.root) fresh = (int)i;
            if (root != fresh) {
                c.why.set(Refusal::GameChanged, "this state has another root for the sequence " + path + " than its file gives it");
                return;
            }
            for (size_t i = 0; i < t.pool.size() && c.ok() && !r.bad; i++)
                loadNode(c, r, *t.pool[i], path + (k ? " tree " + std::to_string(k) : std::string()) + " node " + std::to_string(i));
        }
        o.loaded_ = loaded;
    }

    static bool animoObserver(SeqNode& n, Animo& a, const void*& key, std::function<void(int)>& fn) {
        if (auto* s = dynamic_cast<SeqSpeaking*>(&n)) {
            key = s;
            fn = game().seqOps ? s->animoObserverRiu(&a) : s->animoObserver();
            return true;
        }
        if (auto* e = dynamic_cast<SeqAnimoEvent*>(&n)) {
            key = e;
            fn = e->animoObserver();
            return true;
        }
        return false;
    }

    // ---- the unit ----

    static void saveUnit(SaveCtx& c, Writer& w) {
        UnitResources& ur = objects::unitResources(c.rt);
        ur.prune();
        w.u32((uint32_t)ur.list_.size());
        for (auto& e : ur.list_) {
            w.str(e.name);
            w.u8((uint8_t)e.kind);
            w.i32(e.uses);
            if (e.kind != 'A') continue;
            auto* a = static_cast<const Animo*>(e.ptr);
            // a scene ANIMO's own player is its object's
            // (so is one its LOAD made: "L:", in the record of the ANIMO that holds it)
            if (c.index.paths.count(a) || playerId(c, a).rfind("L:", 0) == 0) {
                w.u32(0);
                continue;
            }
            const PlainAnimoIo& io = plainAnimo();
            if (!io.save) {
                c.notSerialized("a file animation of the unit's resources (" + e.name + ")");
                w.u32(0);
                continue;
            }
            Writer own;
            io.save(c, own, *a);
            w.u32(io.version);
            w.bytes(own.b);
        }
        objects::RandomPlayableView rp = objects::randomPlayableView(c.rt);
        w.flag(rp.exists), w.flag(rp.unit);
        w.u32((uint32_t)rp.entries.size());
        for (auto& [a, e] : rp.entries) {
            w.str(animoRef(c, a));
            w.f64(e->perMinute), w.i32(e->repeats), w.str(e->name);
            w.i32(e->countdown), w.i32(e->target), w.i32(e->played);
        }
    }

    static void loadUnit(LoadCtx& c, Reader& r) {
        UnitResources& ur = objects::unitResources(c.rt);
        ur.prune();
        uint32_t n = r.u32();
        for (uint32_t i = 0; i < n && !r.bad; i++) {
            std::string name = r.str();
            char kind = (char)r.u8();
            int uses = r.i32();
            bool same = i < ur.list_.size() && ur.list_[i].name == name && ur.list_[i].kind == kind;
            if (same) ur.list_[i].uses = uses;
            if (kind == 'A') {
                uint32_t version = r.u32();
                if (version) {
                    std::vector<uint8_t> own = r.bytes();
                    const PlainAnimoIo& io = plainAnimo();
                    if (!io.load || version != io.version) {
                        c.why.set(Refusal::Newer, "this state's file animation " + name + " is of version " + std::to_string(version) + ", this build reads " +
                                                      std::to_string(io.version));
                        return;
                    }
                    if (same) {
                        Reader ro(own);
                        io.load(c, ro, *static_cast<Animo*>(const_cast<void*>(ur.list_[i].ptr)));
                    }
                }
            }
            if (!same) {
                c.notSerialized("the unit's resources as scripts changed them (entry " + std::to_string(i) + ", " + name + ")");
                return;
            }
        }
        if (r.bad) return;
        if (n != ur.list_.size()) {
            c.notSerialized("the unit's resources as scripts changed them (" + std::to_string(n) + " saved, " + std::to_string(ur.list_.size()) + " after the start)");
            return;
        }
        bool exists = r.flag(), unit = r.flag();
        uint32_t entries = r.u32();
        objects::RandomPlayableView rp = objects::randomPlayableView(c.rt);
        if (exists != rp.exists || (exists && unit != rp.unit) || !rp.entries.empty()) {
            c.notSerialized("the unit's CRandomPlayable as scripts made it (no unit made it, or the start already filled it)");
            return;
        }
        // PLAYRAND made each entry: made again in their order (what the make draws, RAND puts back after)
        for (uint32_t i = 0; i < entries && !r.bad; i++) {
            Animo* a = animoByRef(c, r.str());
            double perMinute = r.f64();
            int repeats = r.i32();
            std::string name = r.str();
            int countdown = r.i32(), target = r.i32(), played = r.i32();
            if (!a || r.bad) return;
            a->addRandom(perMinute, repeats, name);
            Animo::RandomEntry& e = *a->random_.back();
            e.countdown = countdown, e.target = target, e.played = played;
        }
    }

    // the unit's CSound4s, in the resources' order
    static void resourceNames(Ctx& c, PlayerNames& n) {
        UnitResources& ur = objects::unitResources(c.rt);
        for (auto& e : ur.list_)
            if (e.kind == 'S' && !e.res.expired()) n.add(static_cast<SoundPlayer*>(const_cast<void*>(e.ptr)), "R:" + e.name);
    }

    static std::string resourceAnimo(Ctx& c, const Animo* a) {
        for (auto& e : objects::unitResources(c.rt).list_)
            if (e.kind == 'A' && e.ptr == a && !e.res.expired()) return "R:" + e.name;
        return {};
    }
    static Animo* resourceAnimo(Ctx& c, const std::string& name) {
        for (auto& e : objects::unitResources(c.rt).list_)
            if (e.kind == 'A' && e.name == name && !e.res.expired()) return static_cast<Animo*>(const_cast<void*>(e.ptr));
        return nullptr;
    }
};

std::string seqNodeName(Ctx& c, const SeqNode* n) {
    if (!n) return {};
    auto& t = StateIo<Sequence>::nodes(c);
    auto it = t.names.find(n);
    if (it != t.names.end()) return it->second;
    c.notSerialized("a sequence node outside every SEQUENCE's tree");
    return "?";
}

SeqNode* seqNodeNamed(LoadCtx& c, const std::string& name) {
    if (name.empty()) return nullptr;
    auto& t = StateIo<Sequence>::nodes(c);
    auto it = t.byName.find(name);
    if (it != t.byName.end()) return it->second;
    c.notSerialized("a sequence node the start does not make (" + name + ")");
    return nullptr;
}

std::string seqNodeNameOfKey(Ctx& c, const void* key) {
    auto& t = StateIo<Sequence>::nodes(c);
    auto it = t.byKey.find(key);
    return it == t.byKey.end() ? std::string() : t.names[it->second];
}

bool seqAnimoObserver(LoadCtx& c, const std::string& name, Animo& a, const void*& key, std::function<void(int)>& fn) {
    if (name.compare(0, 2, "Q:") != 0) return false;
    auto& t = StateIo<Sequence>::nodes(c);
    auto it = t.byName.find(name);
    if (it == t.byName.end()) return false;
    return StateIo<Sequence>::animoObserver(*it->second, a, key, fn);
}

std::string seqPlayableName(Ctx& c, const engine::Playable* p) {
    auto* g = dynamic_cast<const SeqGroup*>(p);
    return g ? seqNodeName(c, g) : std::string();
}

engine::Playable* seqPlayableNamed(LoadCtx& c, const std::string& name) { return dynamic_cast<SeqGroup*>(seqNodeNamed(c, name)); }

std::string animoRef(Ctx& c, const Animo* a) {
    if (!a) return {};
    auto it = c.index.paths.find(a);
    if (it != c.index.paths.end()) return "O:" + it->second;
    // a player a LOAD made that a scene ANIMO holds (a node's scene ANIMO came to share it): the ANIMO part's name. the
    // resources list it too, but the start's do not: its holder's record makes it (w9 sweep ric)
    if (std::string id = playerId(c, a); id.rfind("L:", 0) == 0) return id;
    if (std::string r = StateIo<Sequence>::resourceAnimo(c, a); !r.empty()) return r;
    c.notSerialized("an animation of a sequence that is no object and no resource of the unit");
    return "?";
}

Animo* animoByRef(LoadCtx& c, const std::string& ref) {
    if (ref.empty()) return nullptr;
    if (ref.compare(0, 2, "O:") == 0) return dynamic_cast<Animo*>(c.object(ref.substr(2)));
    if (ref.compare(0, 2, "R:") == 0)
        if (Animo* a = StateIo<Sequence>::resourceAnimo(c, ref.substr(2))) return a;
    if (ref.compare(0, 2, "L:") == 0)
        if (Animo* a = playerById(c, ref)) return a;
    c.notSerialized("an animation of a sequence the start does not make (" + ref + ")");
    return nullptr;
}

void registerUnitState(Registry& reg) {
    SectionIo s;
    s.tag = kUnit;
    s.version = 1;
    s.save = [](SaveCtx& c, Writer& w) { StateIo<Sequence>::saveUnit(c, w); };
    s.load = [](LoadCtx& c, Reader& r) { StateIo<Sequence>::loadUnit(c, r); };
    reg.section(std::move(s));
}

void registerSequenceState(Registry& reg) {
    reg.type<Sequence>("SEQUENCE", 1, kObjs);
    // the resources' names come first: a SOUND's or a tree's player they hold is named by them
    addPlayerNamer(StateIo<Sequence>::resourceNames);
    addPlayerNamer(StateIo<Sequence>::playerNames);
    addNotifierKind({[](Ctx& c, const void* key) { return seqNodeNameOfKey(c, key); }, StateIo<Sequence>::notifier});
}

}
