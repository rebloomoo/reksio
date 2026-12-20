// CMC_Animo and its CAnimo6 player in a save state (engine/state/registry.h). one Animo object is both: the script
// object's part is always written, the player's only while this object's own player is in use (selfLive_).
//
// ANIMO, version 1:
//   str     the object it is a clone of ("" for none): what the maker reads to make a CLONE's copy again
//   the script object: hasPlayer_ (+0x58 set), the player's object ("" its own), +0x63 onFirstFrame (the mouse
//     part, +0x60..+0x62 and +0x64, is INPT's); a text of what the start makes (PRIORITY,
//     TOCANVAS, the collision properties, PRELOAD); the sequences holding it as node names; the IMAGEs a DRAWONTO queued it on;
//     (its PLAYRAND entries are the unit's, UNIT)
//   flag    selfLive_, then the player:
//     the file (name, FileRef, loaded, the +0xc4 it was loaded over), +0x220 event, +0x1ec frame, +0x214 image, +0x238 state, +0x174 status,
//     +0x23c direction, +0x240 last played, +0x244 fps, +0x224 flags, +0x154 visible, +0xf8 opacity, release after
//     use, +0x84/+0x88 anchor, +0x58..+0x64 clip, +0x140 monitored, +0x22c the frame last drawn, +0x44 (the
//     filter's own buffer as a PIXL id, or the frame it is), the streams opened, the events' loop counters (+0x2c),
//     +0x7c/+0x80 position, +0x150/+0x148/+0x14c the turn, +0x258/+0x25c base, +0x38/+0x3c size, +0x230/+0x234
//     global position, +0x1f0 author, +0x200 description, +0x248, +0x218
//     the event records when a script changed them (playReverse's events), each whole
//     the CMC_Animo observers and the holders as objects in their order; the other observers as kinds
//     what a clone shares with its original (Own): the object that writes it, and there: per image the pixels as a
//       PIXL id (0: the file's), the flips, the geometry a filter wrote, the frame sounds made (event,
//       frame: each is named for the sound players' part, SNDP, as "F:" + the player + ":" + event + ":" + frame),
//       the sound settings, the turned frames (PIXL ids), the frame names, the name
//       key counter
//     the frame objects handed out: +0xf8 opacity, +0x15c/+0x160, +0x154 visible, the clip
//     +0x254 the frame sound last played, as its (event, frame)
//   a player no script object is (a LOAD's, made while the object's own was held; the object's player is then
//     "L"): the same player block after the object's own
//   (w1 types) per frame sound also whether risp's rand picked its file and which; after +0x254: flag + the sound
//     name of the CSndStream (+0x1e8), which SNDP knows as "S:" + the player
//   last the players it let go of that live on (leaked_): saveLeaked
// version 2: then u32 n and n flags, rleViewDecoded_ of the players this block wrote, in the order they came (its
//   own, the "L" one, the leaked ones): riu's frame was the drawn one when CAnimo::updateWithCurrentFrame copied its
//   alpha (objects/animo.h). a version 1 block gets n = 0: every player takes the packed frame, which is what the
//   copy holds unless its last Set was onto the frame it had last drawn (a still or a one frame loop in riu); its next
//   Set copies anew. the other games never set it. that one riu case is not exact, and the load goes on anyway (
//   old states keep loading); it changes only strict mode's packed alpha reads
#include "engine/paths.h"
#include "engine/runtime.h"
#include "engine/state/pixels.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "objects/gfx_state.h"
#include "engine/sound_state.h"
#include "objects/object_state.h"
#include "objects/sequence_state.h"

#include <unordered_map>
#include <cstdlib>

namespace bloomoo::engine::state {

using objects::Animo;
using objects::FrameObject;
using engine::SoundPlayer;

namespace {


void putEvent(Writer& w, const formats::AnnEvent& e) {
    w.str(e.name);
    w.bytes(e.raw);
    w.u32((uint32_t)e.imageIndex.size());
    for (int i : e.imageIndex) w.i32(i);
    w.u32((uint32_t)e.frames.size());
    for (auto& f : e.frames) {
        w.u32(f.namePtr), w.u32(f.extraPtr);
        w.u16((uint16_t)f.dx), w.u16((uint16_t)f.dy);
        w.u32(f.unk0c), w.u32(f.soundPtr), w.u32(f.unk14);
        w.u8(f.opacity), w.u8(f.unk19);
        w.u32(f.unk1a);
        w.str(f.name), w.str(f.sound);
        w.bytes(f.extra);
    }
    w.flag(e.refsPastBlock), w.flag(e.refsShort);
}

formats::AnnEvent getEvent(Reader& r) {
    formats::AnnEvent e;
    e.name = r.str();
    e.raw = r.bytes();
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) e.imageIndex.push_back(r.i32());
    for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
        formats::AnnFrameRef f;
        f.namePtr = r.u32(), f.extraPtr = r.u32();
        f.dx = (int16_t)r.u16(), f.dy = (int16_t)r.u16();
        f.unk0c = r.u32(), f.soundPtr = r.u32(), f.unk14 = r.u32();
        f.opacity = r.u8(), f.unk19 = r.u8();
        f.unk1a = r.u32();
        f.name = r.str(), f.sound = r.str();
        f.extra = r.bytes();
        e.frames.push_back(std::move(f));
    }
    e.refsPastBlock = r.flag(), e.refsShort = r.flag();
    return e;
}

}

template <>
struct StateIo<Animo> {
    static std::string filePath(const Animo& o) {
        return o.file_.empty() ? std::string() : resolveFile(o.file_, o.container_ ? o.container_->fileDir() : "");
    }

    // the players, each under its name: a script object's own is its path; one no script object is: "L:" and the
    // first ANIMO, in the tree's order, that holds it (a LOAD's, made while that ANIMO's own was still held), else
    // "U:" and the file name the unit's resources list it under (a sequence's file animation)
    static void eachPlayer(Ctx& c, const std::function<void(const std::string&, Animo&)>& fn) {
        std::unordered_map<const Animo*, bool> seen;
        for (auto& [path, x] : c.index.list) {
            auto* a = dynamic_cast<Animo*>(x);
            if (!a) continue;
            if (a->selfLive_) fn(path, *a);
            Animo* p = a->player_;
            if (p != a && !c.index.paths.count(p) && a->playerRef_.get() == p && p->selfLive_ && seen.insert({p, true}).second) fn("L:" + path, *p);
        }
        for (auto& e : objects::unitResources(c.rt).list_) {
            auto* a = e.kind == 'A' && !e.res.expired() ? static_cast<Animo*>(const_cast<void*>(e.ptr)) : nullptr;
            if (a && !c.index.paths.count(a) && seen.insert({a, true}).second) fn("U:" + e.name, *a);
        }
        // (w1 types) a player an ANIMO let go of with no delete (leaked_) that has no other name
        for (auto& [path, x] : c.index.list)
            if (auto* a = dynamic_cast<Animo*>(x))
                for (size_t i = 0; i < a->leaked_.size(); i++) {
                    Animo* p = a->leaked_[i].get();
                    if (p && p->selfLive_ && !c.index.paths.count(p) && seen.insert({p, true}).second) fn(leakedId(path, i), *p);
                }
    }
    static std::string leakedId(const std::string& path, size_t i) { return "K:" + path + ":" + std::to_string(i); }
    static std::shared_ptr<Animo> leakedAt(LoadCtx& c, const std::string& id) {
        const size_t colon = id.rfind(':');
        if (colon < 2) return nullptr;
        auto it = c.index.byPath.find(id.substr(2, colon - 2));
        auto* a = it == c.index.byPath.end() ? nullptr : dynamic_cast<Animo*>(it->second);
        const size_t i = (size_t)std::atoi(id.c_str() + colon + 1);
        return a && i < a->leaked_.size() ? a->leaked_[i] : nullptr;
    }
    // the name the unit's resources list a player under, "" when they do not
    static std::string listedAs(Ctx& c, const Animo* a) {
        for (auto& e : objects::unitResources(c.rt).list_)
            if (e.kind == 'A' && e.ptr == a && !e.res.expired()) return e.name;
        return {};
    }
    // a save's names: every player's, and who writes an Own (the first player that has it)
    struct Names {
        std::unordered_map<const Animo*, std::string> player;
        std::unordered_map<const void*, std::string> own;
    };
    static Names& names(Ctx& c) {
        auto& slot = c.scratch["animo.names"];
        if (!slot) {
            auto n = std::make_shared<Names>();
            eachPlayer(c, [&](const std::string& id, Animo& a) {
                n->player.insert({&a, id});
                n->own.insert({a.own_.get(), id});
            });
            slot = n;
        }
        return *std::static_pointer_cast<Names>(slot);
    }
    static std::string ownOwner(Ctx& c, const Animo& o) {
        auto& m = names(c).own;
        auto it = m.find(o.own_.get());
        return it == m.end() ? std::string() : it->second;
    }
    static std::vector<std::function<std::string(Ctx&, const void*)>>& observerNamers() {
        static std::vector<std::function<std::string(Ctx&, const void*)>> v;
        return v;
    }
    // a load's observer lists as saved, per player: put in that order once every owner added its own again (the
    // ANIM part asks, after the objects, the unit and the sound players)
    using Saved = std::vector<std::pair<Animo*, std::vector<std::string>>>;
    static Saved& savedObservers(Ctx& c) {
        auto& slot = c.scratch["animo.observers"];
        if (!slot) slot = std::make_shared<Saved>();
        return *std::static_pointer_cast<Saved>(slot);
    }
    static void arrange(LoadCtx& c) {
        for (auto& [player, kinds] : savedObservers(c)) {
            std::vector<std::string> now = observerKinds(c, *player);
            std::vector<bool> used(now.size(), false);
            std::vector<std::pair<const void*, std::function<void(int)>>> list;
            for (auto& k : kinds) {
                size_t i = 0;
                while (k != "N" && i < now.size() && (used[i] || now[i] != k)) i++;
                if (k != "N" && i == now.size()) {
                    c.notSerialized("an observer of an animation that nothing added again (" + k + " of " + player->name() + " " + player->file_ + ")");
                    continue;
                }
                if (k == "N") {
                    list.push_back({nullptr, {}});
                } else {
                    used[i] = true;
                    list.push_back(player->observers_[i]);
                }
            }
            player->observers_ = std::move(list);
        }
        savedObservers(c).clear();
    }

    // a player back from its name
    static Animo* playerOf(LoadCtx& c, const std::string& id) {
        if (id.rfind("U:", 0) == 0) {
            for (auto& e : objects::unitResources(c.rt).list_)
                if (e.kind == 'A' && e.name == id.substr(2) && !e.res.expired()) return static_cast<Animo*>(const_cast<void*>(e.ptr));
            c.notSerialized("a file animation of the unit's resources the start does not make (" + id.substr(2) + ")");
            return nullptr;
        }
        if (id.rfind("K:", 0) == 0) return leakedAt(c, id).get();
        if (id.rfind("L:", 0) != 0) return dynamic_cast<Animo*>(c.object(id));
        auto* a = dynamic_cast<Animo*>(c.object(id.substr(2)));
        return a && a->playerRef_ ? a->playerRef_.get() : nullptr;
    }
    // the handle a holder keeps of a player that is no script object's own
    static std::shared_ptr<Animo> handleOf(LoadCtx& c, const std::string& id) {
        if (id.rfind("U:", 0) == 0) {
            for (auto& e : objects::unitResources(c.rt).list_)
                if (e.kind == 'A' && e.name == id.substr(2)) return std::static_pointer_cast<Animo>(e.res.lock());
            return nullptr;
        }
        if (id.rfind("K:", 0) == 0) return leakedAt(c, id);
        auto* a = dynamic_cast<Animo*>(c.object(id.substr(2)));
        return a ? a->playerRef_ : nullptr;
    }

    // (w1 types) the players it let go of with no delete, which stay on the screen and in the animation manager:
    // u32 n, then each as its player's name; one that has no other name is "K:PATH:I" and its player block
    // follows; "-" one that is no player any more
    static void saveLeaked(SaveCtx& c, Writer& w, const Animo& o, const std::string& path, std::vector<const Animo*>& written) {
        w.u32((uint32_t)o.leaked_.size());
        for (size_t i = 0; i < o.leaked_.size(); i++) {
            const Animo* q = o.leaked_[i].get();
            std::string id = !q || !q->selfLive_ ? std::string("-") : playerId(c, q);
            w.str(id);
            if (id == leakedId(path, i)) savePlayer(c, w, *q, id), written.push_back(q);
            else if (id == "?") c.notSerialized("a player " + path + " let go of that nothing names");
        }
    }
    static void loadLeaked(LoadCtx& c, Reader& r, Animo& o, const std::string& path, std::vector<Animo*>& read) {
        uint32_t n = r.u32();
        if (r.bad || n > 4096) {
            r.bad = true;
            return;
        }
        o.leaked_.assign(n, nullptr);
        Animo* self = &o;
        LoadCtx* cp = &c;
        for (uint32_t i = 0; i < n && !r.bad && !c.why; i++) {
            std::string id = r.str();
            if (id == leakedId(path, i) || id == "-") {
                auto np = std::make_shared<Animo>(o.container_, nullptr);
                np->setName(o.name_);
                np->hasPlayer_ = np->selfLive_ = id != "-";
                o.leaked_[i] = np;
                if (id != "-") loadPlayer(c, r, *np, id), read.push_back(np.get());
            } else {
                later(c, [self, cp, id, i] {
                    if (id.find(':') != std::string::npos && id[1] == ':') self->leaked_[i] = handleOf(*cp, id);
                    else if (Animo* p = playerOf(*cp, id)) self->leaked_[i] = p->selfRef();
                });
            }
        }
    }
    // the frame sounds, for the sound players' part: "F:" + the player + the event and the frame
    static void soundNames(Ctx& c, PlayerNames& n) {
        eachPlayer(c, [&](const std::string& id, Animo& a) {
            for (auto& [key, p] : a.own_->frameSounds)
                if (p) n.add(p.get(), "F:" + id + ":" + std::to_string(key.first) + ":" + std::to_string(key.second));
            // (w1 types) its CSndStream, outside the manager
            if (a.stream_) n.add(a.stream_.get(), "S:" + id);
        });
    }

    // what the start makes of the element and the scene: told apart, not stored
    static std::string made(const Animo& o) {
        std::string t = std::to_string(o.priority);
        for (bool b : {o.toCanvas, o.monitorCollisionProp, o.monitorCollisionAlphaProp, o.preloadProp, o.plainCAnimo, o.attachedFilterOn_,
                       o.attachedChangeOn_})
            t += b ? '1' : '0';
        return t;
    }

    // (w1 types) CMC_Animo +0x68, the sequence nodes holding it, by the nodes' names (objects/sequence_state.h) in
    // the list's order: u32 n, then str the node, flag it has a substAnimation side, flag the node was freed. the
    // entries themselves are the start's (a tree's load adds them): a load puts them in the saved order, takes out
    // the ones the state does not have (removeSeq) and marks the freed ones
    static void saveSeqs(SaveCtx& c, Writer& w, const Animo& o, const std::string& path) {
        w.u32((uint32_t)o.seqs_.size());
        for (auto& q : o.seqs_) {
            std::string node = seqNodeNameOfKey(c, q.key);
            if (node.empty()) c.notSerialized("a sequence's hold on " + path + " whose node is in no SEQUENCE's tree");
            w.str(node);
            w.flag(q.subst != nullptr), w.flag(q.freed);
        }
    }
    static void loadSeqs(LoadCtx& c, Reader& r, Animo& o, const std::string& path) {
        struct Saved {
            std::string node;
            bool subst, freed;
        };
        std::vector<Saved> saved;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            Saved q;
            q.node = r.str();
            q.subst = r.flag(), q.freed = r.flag();
            saved.push_back(std::move(q));
        }
        Animo* self = &o;
        LoadCtx* cp = &c;
        // (the nodes' names need every SEQUENCE's record loaded)
        later(c, [self, cp, saved, path] {
            std::vector<Animo::SeqRef> now = std::move(self->seqs_), out;
            std::vector<bool> used(now.size(), false);
            for (auto& q : saved) {
                size_t i = 0;
                while (i < now.size() && (used[i] || (now[i].subst != nullptr) != q.subst || seqNodeNameOfKey(*cp, now[i].key) != q.node)) i++;
                if (i == now.size()) {
                    cp->notSerialized("a sequence's hold on " + path + " that the start does not make (" + q.node + ")");
                    continue;
                }
                used[i] = true;
                now[i].freed = q.freed;
                out.push_back(now[i]);
            }
            self->seqs_ = std::move(out);
        });
    }

    // the observers that are no CMC_Animo, in their order: N a removed one, R<i> the PLAYRAND entry i, "=" + the
    // name its owner gives it (a sequence's node, a STATICFILTER's record), X one nobody names
    static std::vector<std::string> observerKinds(Ctx& c, const Animo& o) {
        std::vector<std::string> v;
        for (auto& [key, fn] : o.observers_) {
            std::string k = key ? "X" : "N";
            for (size_t i = 0; i < o.random_.size(); i++)
                if (key == o.random_[i].get()) k = "R" + std::to_string(i);
            // one its owner names (objects/gfx_state.h observerNames): "=" and the name
            if (k == "X")
                for (auto& name : observerNamers())
                    if (std::string id = name(c, key); !id.empty()) k = "=" + id;
            v.push_back(k);
        }
        return v;
    }

    // another animation as its path; one that is not in the tree is named in the refusal
    static std::string other(SaveCtx& c, const Animo* a, const std::string& what) {
        if (c.index.paths.count(a)) return c.pathOf(a);
        c.notSerialized(what + " that is not in the scene tree (" + a->name() + " " + a->file_ + ")");
        return "?";
    }

    static void saveOwn(SaveCtx& c, Writer& w, const Animo& o, const std::string& path) {
        const Animo::Own& own = *o.own_;
        const std::string file = filePath(o);
        w.u32((uint32_t)own.images.size());
        for (size_t i = 0; i < own.images.size(); i++) {
            PixelOrigin from;
            from.kind = 'A';
            from.path = file;
            from.index = (int)i;
            from.prior = o.data_ ? o.data_->prior : 0;
            // (the file's frame is decoded for the compare)
            if (own.images[i] && o.data_ && (int)i < o.numImages()) from.file = &o.data_->image((int)i);
            w.u32(putPixels(c, own.images[i].get(), &from));
        }
        w.bytes(own.flipH), w.bytes(own.flipV);
        w.u32((uint32_t)own.geo.size());
        for (auto& g : own.geo) w.flag(g.set), w.i32(g.x), w.i32(g.y), w.i32(g.w), w.i32(g.h);
        w.u32((uint32_t)own.frameSounds.size());
        for (auto& [key, p] : own.frameSounds) {
            w.i32(key.first), w.i32(key.second);
            w.flag(p != nullptr);
            // (w1 types) risp makes the sound of a name with ';' anew on every play, of the file rand picked: that
            // file, as the sound it holds names it
            auto* ref = o.frameRef(key.first, key.second);
            const bool picked = p && game().animoFrameSoundRisp && (!ref || ref->sound.find(';') != std::string::npos);
            w.flag(picked);
            w.str(picked && p->data() ? p->data()->source : std::string());
        }
        w.flag(own.hasVolume), w.flag(own.hasPan), w.flag(own.hasFreq);
        w.i32(own.volumeCb), w.i32(own.panCb), w.i32(own.freq);
        w.u32((uint32_t)own.rotated.size());
        for (auto& [img, bmp] : own.rotated) w.i32(img), w.u32(putPixels(c, &bmp));
        w.u32((uint32_t)own.names.size());
        for (auto& [key, name] : own.names) w.i32(key.first), w.i32(key.second), w.str(name);
        w.i32(own.freshNameKey);
    }

    static void loadOwn(LoadCtx& c, Reader& r, Animo& o, const std::string& path) {
        auto own = std::make_shared<Animo::Own>();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) own->images.push_back(getPixels(c, r.u32()));
        own->flipH = r.bytes(), own->flipV = r.bytes();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            Animo::Own::Geo g;
            g.set = r.flag(), g.x = r.i32(), g.y = r.i32(), g.w = r.i32(), g.h = r.i32();
            own->geo.push_back(g);
        }
        // the old frame sounds leave the sound manager with the old Own
        o.slot_ = nullptr;
        o.own_ = own;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int ev = r.i32(), fr = r.i32();
            bool has = r.flag(), picked = r.flag();
            std::string pick = r.str();
            auto& p = own->frameSounds[{ev, fr}];
            if (!has) continue;
            if (picked) {
                // as risp's PlaySoundFX made it of the token it drew
                p = std::make_unique<SoundPlayer>(c.rt.clock(), c.rt.mixer(), &c.rt.sounds());
                if (!pick.empty()) p->setData(c.rt.resources().sound(pick));
                o.applySoundSettings(*p);
                forgetPlayerNames(c);
                continue;
            }
            auto* ref = o.frameRef(ev, fr);
            if (!ref || ref->sound.empty()) {
                // the changed file has no sound at that frame now: none made there
                own->frameSounds.erase({ev, fr});
                continue;
            }
            // made as its first play made it; the sound players' part finds it by its name and gives it its place
            // in the manager and its fields
            p = o.makeFrameSound(c.rt, ref->sound);
            forgetPlayerNames(c);
        }
        own->hasVolume = r.flag(), own->hasPan = r.flag(), own->hasFreq = r.flag();
        own->volumeCb = r.i32(), own->panCb = r.i32(), own->freq = r.i32();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int img = r.i32();
            if (auto b = getPixels(c, r.u32())) own->rotated[img] = *b;
        }
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            int a = r.i32(), b = r.i32();
            own->names[{a, b}] = r.str();
        }
        own->freshNameKey = r.i32();
    }

    static void savePlayer(SaveCtx& c, Writer& w, const Animo& o, const std::string& path) {
        const std::string file = filePath(o);
        w.str(o.file_);
        (file.empty() ? FileRef{} : refOf(file)).save(w);
        w.flag(o.data_ != nullptr);
        // (w1 types) the +0xc4 it was loaded over: a PAK or PIK file's frames are decoded by it
        w.i32(o.data_ ? o.data_->prior : 0);
        for (int v : {o.ev, o.frame, o.image, o.state, o.pstatus, (int)o.reverse, o.lastPlayed, o.fps}) w.i32(v);
        w.u32(o.flags);
        w.flag(o.visible);
        w.u8(o.opacity);
        w.flag(o.flushAfterPlayed);
        w.i32(o.anchorX), w.i32(o.anchorY);
        putRect(w, o.clip);
        w.flag(o.monitorCollisions);
        w.i32(o.drawnImage_);
        w.flag(o.data44Own_);
        w.i32(o.data44Frame_);
        w.u32(putPixels(c, o.data44_.get()));
        w.i32(o.streamOpens_);
        w.u32((uint32_t)o.loopCounters_.size());
        for (uint16_t v : o.loopCounters_) w.u16(v);
        w.i32(o.px_), w.i32(o.py_);
        w.f32(o.rotAngle_), w.f32(o.rotSx_), w.f32(o.rotSy_);
        w.i32(o.baseX_), w.i32(o.baseY_);
        w.i32(o.w_), w.i32(o.h_);
        w.i32(o.gx_), w.i32(o.gy_);
        w.str(o.author_), w.str(o.description_);
        w.u16(o.randomFrames_);
        w.u8((uint8_t)o.loadAtStart_);
        // the event records, once they are this player's own
        w.flag(o.evs_.has);
        if (o.evs_.has) {
            w.u32((uint32_t)o.evs_.events.size());
            for (auto& e : o.evs_.events) putEvent(w, e);
            w.u32((uint32_t)o.evs_.noSound.size());
            for (bool b : o.evs_.noSound) w.flag(b);
            w.u32((uint32_t)o.evs_.nameKeys.size());
            for (auto& keys : o.evs_.nameKeys) {
                w.u32((uint32_t)keys.size());
                for (auto& k : keys) w.i32(k.first), w.i32(k.second);
            }
        }
        w.u32((uint32_t)o.cmcObs_.size());
        for (Animo* a : o.cmcObs_) w.str(other(c, a, "an observer of " + path));
        w.u32((uint32_t)o.holders_.size());
        for (Animo* a : o.holders_) w.str(other(c, a, "a holder of " + path));
        auto kinds = observerKinds(c, o);
        w.u32((uint32_t)kinds.size());
        for (auto& k : kinds) {
            if (k == "X") c.notSerialized("an observer of " + path + " that nobody names");
            w.str(k);
        }
        std::string owner = ownOwner(c, o);
        w.str(owner);
        if (owner == path) saveOwn(c, w, o, path);
        w.u32((uint32_t)o.frameObjs_.size());
        for (auto& f : o.frameObjs_) {
            w.flag(f != nullptr);
            if (!f) continue;
            w.u8(f->opacity);
            w.i32(f->posOffX), w.i32(f->posOffY);
            w.flag(f->visible_);
            putRect(w, f->clip_);
        }
        std::pair<int, int> slot{-1, -1};
        for (auto& [key, p] : o.own_->frameSounds)
            if (p && p.get() == o.slot_) slot = key;
        w.flag(o.slot_ != nullptr);
        w.i32(slot.first), w.i32(slot.second);
        if (o.slot_ && slot.first < 0) c.notSerialized("the frame sound of " + path + " that is no longer its player's");
        // (w1 types) +0x1e8, the CSndStream of a streamed frame sound, by the sound name it was made of
        w.flag(o.stream_ != nullptr);
        w.str(o.stream_ ? o.streamSound_ : std::string());
    }

    static void loadPlayer(LoadCtx& c, Reader& r, Animo& o, const std::string& path) {
        std::string file = r.str();
        FileRef ref = FileRef::load(r);
        bool loaded = r.flag();
        int prior = r.i32();
        if (r.bad) return;
        if (!ref.path.empty()) c.noteFile(ref);
        // another file than the start's, or one a script loaded later: the decoded file from the cache
        if (!loaded) {
            o.data_.reset();
        } else if (!o.data_ || o.file_ != file || o.data_->prior != prior) {
            o.file_ = file;
            o.data_ = c.rt.resources().ann(filePath(o), prior);
            if (!o.data_) {
                c.why.set(Refusal::DataChanged, "the game data changed: " + ref.path);
                return;
            }
        }
        o.file_ = file;
        o.ev = r.i32(), o.frame = r.i32(), o.image = r.i32(), o.state = r.i32(), o.pstatus = r.i32();
        o.reverse = r.i32(), o.lastPlayed = r.i32(), o.fps = r.i32();
        o.flags = r.u32();
        o.visible = r.flag();
        o.opacity = r.u8();
        o.flushAfterPlayed = r.flag();
        o.anchorX = r.i32(), o.anchorY = r.i32();
        o.clip = getRect(r);
        o.monitorCollisions = r.flag();
        o.drawnImage_ = r.i32();
        o.data44Own_ = r.flag();
        o.data44Frame_ = r.i32();
        o.data44_ = getPixels(c, r.u32());
        o.streamOpens_ = r.i32();
        o.loopCounters_.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) o.loopCounters_.push_back(r.u16());
        o.px_ = r.i32(), o.py_ = r.i32();
        o.rotAngle_ = r.f32(), o.rotSx_ = r.f32(), o.rotSy_ = r.f32();
        o.baseX_ = r.i32(), o.baseY_ = r.i32();
        o.w_ = r.i32(), o.h_ = r.i32();
        o.gx_ = r.i32(), o.gy_ = r.i32();
        o.author_ = r.str(), o.description_ = r.str();
        o.randomFrames_ = r.u16();
        o.loadAtStart_ = (int8_t)r.u8();
        o.strideViewOf_ = nullptr;
        o.evs_ = {};
        o.evs_.has = r.flag();
        if (o.evs_.has) {
            for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) o.evs_.events.push_back(getEvent(r));
            for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) o.evs_.noSound.push_back(r.flag());
            for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
                std::vector<std::pair<int, int>> keys;
                for (uint32_t k = 0, m = r.u32(); k < m && !r.bad; k++) {
                    int a = r.i32(), b = r.i32();
                    keys.push_back({a, b});
                }
                o.evs_.nameKeys.push_back(std::move(keys));
            }
        }
        std::vector<std::string> cmc, holders, kinds;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) cmc.push_back(r.str());
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) holders.push_back(r.str());
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) kinds.push_back(r.str());
        if (r.bad) return;
        Animo* self = &o;
        LoadCtx* cp = &c;
        later(c, [self, cp, cmc, holders] {
            self->cmcObs_.clear();
            for (auto& p : cmc)
                if (auto* a = dynamic_cast<Animo*>(cp->object(p))) {
                    self->cmcObs_.push_back(a);
                    a->observed_.push_back(self);
                }
            self->holders_.clear();
            for (auto& p : holders)
                if (auto* a = dynamic_cast<Animo*>(cp->object(p))) self->holders_.push_back(a);
        });
        // the other observers come back with their owners (a PLAYRAND entry with the unit, a node with its
        // sequence, a record with its filter): the saved order is put over them then (arrange)
        savedObservers(c).push_back({&o, kinds});
        std::string owner = r.str();
        auto slotOf = [self](int ev, int fr, bool has) {
            auto it = self->own_->frameSounds.find({ev, fr});
            self->slot_ = has && it != self->own_->frameSounds.end() ? it->second.get() : nullptr;
        };
        if (owner == path) loadOwn(c, r, o, path);
        if (r.bad || c.why.kind == Refusal::DataChanged) return;
        size_t nf = r.u32();
        if (nf > (1u << 20)) r.bad = true;
        if (r.bad) return;
        // a changed file with fewer pictures (no warning): the frames past its last are read and
        // passed over
        const size_t keep = std::min(nf, (size_t)std::max(o.numImages(), 0));
        if (keep < nf) c.dataChanged = true;
        o.frameObjs_.resize(keep);
        for (size_t i = 0; i < nf && !r.bad; i++) {
            if (!r.flag()) {
                if (i < keep) o.frameObjs_[i].reset();
                continue;
            }
            FrameObject past(o, (int)i);
            if (i < keep && !o.frameObjs_[i]) o.frameObjs_[i] = std::make_unique<FrameObject>(o, (int)i);
            FrameObject& f = i < keep ? *o.frameObjs_[i] : past;
            f.opacity = r.u8();
            f.posOffX = r.i32(), f.posOffY = r.i32();
            f.visible_ = r.flag();
            f.clip_ = getRect(r);
        }
        // what a redraw leaves on the player is the state's, not the load's own redraw's
        {
            Animo* p = &o;
            int drawn = o.drawnImage_, frame = o.data44Frame_;
            bool own = o.data44Own_;
            auto data = o.data44_;
            std::vector<uint8_t> opacity;
            for (auto& f : o.frameObjs_) opacity.push_back(f ? f->opacity : 0);
            c.afterRedraw.push_back([p, drawn, frame, own, data, opacity] {
                p->drawnImage_ = drawn, p->data44Frame_ = frame, p->data44Own_ = own, p->data44_ = data;
                for (size_t i = 0; i < opacity.size() && i < p->frameObjs_.size(); i++)
                    if (p->frameObjs_[i]) p->frameObjs_[i]->opacity = opacity[i];
            });
        }
        bool hasSlot = r.flag();
        int sev = r.i32(), sfr = r.i32();
        // made again as PlaySoundFX made it; the sound players' part finds it by its name and gives it its fields
        bool hasStream = r.flag();
        std::string streamSound = r.str();
        o.stream_.reset();
        o.streamSound_ = streamSound;
        if (hasStream && !r.bad) {
            o.stream_ = o.makeStream(c.rt, streamSound);
            forgetPlayerNames(c);
        }
        if (owner == path) slotOf(sev, sfr, hasSlot);
        else
            later(c, [self, cp, owner, slotOf, sev, sfr, hasSlot] {
                Animo* a = playerOf(*cp, owner);
                if (!a) return;
                self->own_ = a->own_;
                slotOf(sev, sfr, hasSlot);
            });
    }

    static void save(SaveCtx& c, Writer& w, const Animo& o) {
        const std::string path = c.pathOf(&o);
        w.str(cloneSource(c, o));
        w.flag(o.hasPlayer_);
        // the player: "" its own, a script object's, "L" one of its own making written below, "L:" + the ANIMO that
        // writes the one it shares, "U:" + a file animation of the unit's resources
        std::string ref;
        if (o.player_ != &o && !c.index.paths.count(o.player_)) {
            auto it = names(c).player.find(o.player_);
            if (it == names(c).player.end()) c.notSerialized("the player of " + path + " that no script object holds");
            else ref = it->second;
            w.str(ref == "L:" + path ? "L" : ref.empty() ? "?" : ref);
        } else {
            w.str(o.player_ == &o ? std::string() : c.pathOf(o.player_));
        }
        w.flag(o.onFirstFrame);
        w.str(made(o));
        saveSeqs(c, w, o, path);
        w.u32((uint32_t)o.drawnOnto_.size());
        for (auto& n : o.drawnOnto_) w.str(n);
        w.flag(o.selfLive_);
        std::vector<const Animo*> written;
        if (o.selfLive_) savePlayer(c, w, o, path), written.push_back(&o);
        if (ref == "L:" + path) {
            // (one the resources list may be the start's own, a sequence's file animation this ANIMO came to share)
            w.str(listedAs(c, o.player_));
            savePlayer(c, w, *o.player_, ref);
            written.push_back(o.player_);
        }
        saveLeaked(c, w, o, path, written);
        // (version 2)
        w.u32((uint32_t)written.size());
        for (const Animo* a : written) w.flag(a->rleViewDecoded_);
    }

    static void load(LoadCtx& c, Reader& r, Animo& o) {
        const std::string path = c.pathOf(&o);
        r.str();
        bool hasPlayer = r.flag();
        std::string player = r.str();
        bool onFirstFrame = r.flag();
        std::string was = r.str();
        loadSeqs(c, r, o, path);
        if (r.bad) return;
        c.sameAsStart("the animation " + path + " as a script changed what its element gave it (priority)", was, made(o));
        o.hasPlayer_ = hasPlayer;
        o.onFirstFrame = onFirstFrame;
        Animo* self = &o;
        LoadCtx* cp = &c;
        if (player == "L") {
            // made with the record's end, below
        } else {
            later(c, [self, cp, player] {
                Animo* p = player.empty() ? self : playerOf(*cp, player);
                if (!p) return;
                self->player_ = p;
                if (p == self) self->playerRef_.reset();
                else if (player.rfind("L:", 0) == 0 || player.rfind("U:", 0) == 0) self->playerRef_ = handleOf(*cp, player);
                else self->playerRef_ = p->selfRef();
            });
        }
        o.drawnOnto_.clear();
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) o.drawnOnto_.push_back(r.str());
        o.observed_.clear();
        o.selfLive_ = r.flag();
        std::vector<Animo*> read;
        if (o.selfLive_) {
            loadPlayer(c, r, o, path);
            read.push_back(&o);
        } else {
            // no player of its own: nothing observes it, nothing holds it
            o.cmcObs_.clear();
            o.holders_.clear();
            o.slot_ = nullptr;
        }
        if (player == "L" && !r.bad && !c.why) {
            // the one the start's resources have under that name, when it is no script object's; else a CAnimo6 of
            // its own making, as freshPlayer's
            std::shared_ptr<Animo> np;
            if (std::string listed = r.str(); !listed.empty())
                for (auto& e : objects::unitResources(c.rt).list_)
                    if (e.kind == 'A' && e.name == listed && !c.index.paths.count(static_cast<const Animo*>(e.ptr)))
                        np = std::static_pointer_cast<Animo>(e.res.lock());
            if (!np) {
                np = std::make_shared<Animo>(o.container_, nullptr);
                np->setName(o.name_);
            }
            np->hasPlayer_ = np->selfLive_ = true;
            o.playerRef_ = np;
            o.player_ = np.get();
            loadPlayer(c, r, *np, "L:" + path);
            read.push_back(np.get());
        }
        if (!r.bad && !c.why) loadLeaked(c, r, o, path, read);
        if (r.bad || c.why) return;
        // (version 2) the players' rleViewDecoded_, as many as the block has
        for (Animo* a : read) a->rleViewDecoded_ = false;
        for (uint32_t i = 0, n = r.u32(); i < n && !r.bad; i++) {
            bool v = r.flag();
            if (i < read.size()) read[i]->rleViewDecoded_ = v;
        }
    }
};

void observerNames(std::function<std::string(Ctx&, const void* key)> name) { StateIo<Animo>::observerNamers().push_back(std::move(name)); }
void arrangeObservers(LoadCtx& c) { StateIo<Animo>::arrange(c); }
std::string playerId(Ctx& c, const Animo* a) {
    if (auto it = c.index.paths.find(a); it != c.index.paths.end()) return it->second;
    auto& m = StateIo<Animo>::names(c).player;
    auto it = m.find(a);
    return it == m.end() ? std::string("?") : it->second;
}
Animo* playerById(LoadCtx& c, const std::string& id) { return StateIo<Animo>::playerOf(c, id); }

void registerAnimoState(Registry& reg) {
    reg.type<Animo>("ANIMO", 2, kObjs);
    // version 1 to 2: no players' rleViewDecoded_ (u32 0 at the block's end), the header says what that gives
    reg.migrateType("ANIMO", 1, [](Reader& old, Writer& out, Refusal&) {
        std::vector<uint8_t> b(old.left());
        old.raw(b.data(), b.size());
        out.raw(b.data(), b.size());
        out.u32(0);
    });
    // g3 sound's seams: the frame sounds' names, a sequence's node as an observer, a file animation that is no
    // script object (the unit's resources keep it: its block is the player's, under "U:" and its file name)
    addPlayerNamer(StateIo<Animo>::soundNames);
    observerNames([](Ctx& c, const void* key) { return seqNodeNameOfKey(c, key); });
    PlainAnimoIo io;
    io.version = 1;
    // the player block, then (an older build's block ends before it) rleViewDecoded_
    io.save = [](SaveCtx& c, Writer& w, const Animo& a) {
        StateIo<Animo>::savePlayer(c, w, a, playerId(c, &a));
        w.flag(a.rleViewDecoded_);
    };
    io.load = [](LoadCtx& c, Reader& r, Animo& a) {
        std::string id;
        StateIo<Animo>::eachPlayer(c, [&](const std::string& name, Animo& p) {
            if (&p == &a) id = name;
        });
        StateIo<Animo>::loadPlayer(c, r, a, id);
        a.rleViewDecoded_ = r.left() > 0 && r.flag();
    };
    setPlainAnimoIo(std::move(io));
}

}
