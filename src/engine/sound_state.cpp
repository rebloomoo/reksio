// SNDP of a save state (engine/sound_state.h): every CSound4, the CSoundManager's list order with them.
//
// version 1: u32 count, u32 of them in the manager (those first, in its order), then per player:
//   str name, flag in the manager, flag the node's owned byte (+5),
//   flag active (node +4), str fileName, flag freed,
//   flag a file + str its source, u64 frames, i32 rate, i32 channels,
//   flag buffer (+0x88), flag playing, flag looping, i32 the buffer's volume, pan, frequency,
//   i32 state (+0x1c), u32 start (game clock), u64 start frame, u32 kept position (+0x94), i32 voice id,
//   i32 volume (+0x6c), pan (+0x70), frequency (+0x74), flag the finish signal (+0x90), flag FLUSHAFTERPLAYED (+0x8f),
//   u32 notifiers + str each owner's name, in order,
//   flag randomized, u32 children, i32 the child last picked (-1 none)
// then, only in a run under BLOOMOO_SOUNDENDS (trace diffs): u32 lists + per list str key, u32 ends taken from it;
//   u32 players whose end was taken (SoundPlayer::traceEnded_) + str each name
// a sound's end is SoundPlayer::playing: start, start frame, the buffer's rate and the file's length against the game
// clock, so with these and CLOK the finish comes on the pass it would have; the voice id is what AUDI puts the
// audible copy back under
#include "engine/sound_state.h"

#include "engine/runtime.h"

#include <algorithm>
#include <cstdlib>

namespace bloomoo::engine::state {

namespace {
std::vector<std::function<void(Ctx&, PlayerNames&)>>& namers() {
    static std::vector<std::function<void(Ctx&, PlayerNames&)>> v;
    return v;
}
std::vector<NotifierKind>& kinds() {
    static std::vector<NotifierKind> v;
    return v;
}
const char* const kScratch = "sound players";
}

void PlayerNames::add(SoundPlayer* p, const std::string& name) {
    if (!p || names.count(p)) return;
    std::string n = name;
    for (int k = 2; byName.count(n); k++) n = name + "#" + std::to_string(k);
    list.push_back({n, p});
    names[p] = n;
    byName[n] = p;
}

void addPlayerNamer(std::function<void(Ctx&, PlayerNames&)> namer) { namers().push_back(std::move(namer)); }
void addNotifierKind(NotifierKind k) { kinds().push_back(std::move(k)); }
void forgetPlayerNames(Ctx& c) { c.scratch.erase(kScratch); }

template <>
struct StateIo<SoundManager> {
    static PlayerNames& names(Ctx& c) {
        auto& slot = c.scratch[kScratch];
        if (slot) return *std::static_pointer_cast<PlayerNames>(slot);
        auto n = std::make_shared<PlayerNames>();
        slot = n;
        for (auto& f : namers()) f(c, *n);
        // a CRandomizedSound's own CSound4s, under it (the list grows as they are named)
        for (size_t i = 0; i < n->list.size(); i++) {
            auto [name, p] = n->list[i];
            for (size_t k = 0; k < p->randomChildren_.size(); k++) n->add(p->randomChildren_[k].get(), name + "/" + std::to_string(k));
        }
        return *n;
    }

    static std::string notifierName(Ctx& c, const void* key) {
        for (auto& k : kinds())
            if (std::string n = k.nameOf(c, key); !n.empty()) return n;
        return {};
    }

    struct Rec {
        std::string name;
        bool managed = false, owned = false;
        bool active = false, freed = false;
        std::string fileName;
        bool hasPcm = false;
        std::string source;
        uint64_t frames = 0;
        int32_t rate = 0, channels = 0;
        bool buffer = false, playing = false, looping = false;
        int32_t bufVol = 0, bufPan = 0, bufFreq = 0, state = 0;
        uint32_t start = 0;
        uint64_t startFrame = 0;
        uint32_t keptPos = 0;
        int32_t voice = 0, volume = 0, pan = 0, freq = 0;
        bool notifyStop = true, flushAfter = false;
        std::vector<std::string> notifiers;
        bool randomized = false;
        uint32_t children = 0;
        int32_t current = -1;
    };

    static Rec of(Ctx& c, const SoundPlayer& p, const std::string& name) {
        Rec r;
        r.name = name;
        r.active = p.active, r.freed = p.freed_;
        r.fileName = p.fileName;
        if (p.pcm_) {
            r.hasPcm = true;
            r.source = p.pcm_->source;
            r.frames = p.pcm_->frames(), r.rate = p.pcm_->rate, r.channels = p.pcm_->channels;
        }
        r.buffer = p.buffer_, r.playing = p.bufPlaying_, r.looping = p.bufLooping_;
        r.bufVol = p.bufVol_, r.bufPan = p.bufPan_, r.bufFreq = p.bufFreq_, r.state = p.state_;
        r.start = p.start_, r.startFrame = p.startFrame_, r.keptPos = p.keptPos_;
        r.voice = p.voice_, r.volume = p.volumeCb_, r.pan = p.panCb_, r.freq = p.freq_;
        r.notifyStop = p.notifyStop_, r.flushAfter = p.flushAfterPlayed_;
        for (auto& n : p.notifiers_) {
            std::string who = notifierName(c, n.first);
            if (who.empty()) {
                c.notSerialized("a listener of the sound player " + name + " that nobody names");
                who = "?";
            }
            r.notifiers.push_back(who);
        }
        r.randomized = p.randomized_;
        r.children = (uint32_t)p.randomChildren_.size();
        for (size_t k = 0; k < p.randomChildren_.size(); k++)
            if (p.randomChildren_[k].get() == p.randomCurrent_) r.current = (int32_t)k;
        return r;
    }

    static void put(Writer& w, const Rec& r) {
        w.str(r.name);
        w.flag(r.managed), w.flag(r.owned);
        w.flag(r.active), w.str(r.fileName), w.flag(r.freed);
        w.flag(r.hasPcm), w.str(r.source), w.u64(r.frames), w.i32(r.rate), w.i32(r.channels);
        w.flag(r.buffer), w.flag(r.playing), w.flag(r.looping);
        w.i32(r.bufVol), w.i32(r.bufPan), w.i32(r.bufFreq);
        w.i32(r.state), w.u32(r.start), w.u64(r.startFrame), w.u32(r.keptPos), w.i32(r.voice);
        w.i32(r.volume), w.i32(r.pan), w.i32(r.freq), w.flag(r.notifyStop), w.flag(r.flushAfter);
        w.u32((uint32_t)r.notifiers.size());
        for (auto& n : r.notifiers) w.str(n);
        w.flag(r.randomized), w.u32(r.children), w.i32(r.current);
    }

    static Rec get(Reader& r) {
        Rec x;
        x.name = r.str();
        x.managed = r.flag(), x.owned = r.flag();
        x.active = r.flag(), x.fileName = r.str(), x.freed = r.flag();
        x.hasPcm = r.flag(), x.source = r.str(), x.frames = r.u64(), x.rate = r.i32(), x.channels = r.i32();
        x.buffer = r.flag(), x.playing = r.flag(), x.looping = r.flag();
        x.bufVol = r.i32(), x.bufPan = r.i32(), x.bufFreq = r.i32();
        x.state = r.i32(), x.start = r.u32(), x.startFrame = r.u64(), x.keptPos = r.u32(), x.voice = r.i32();
        x.volume = r.i32(), x.pan = r.i32(), x.freq = r.i32(), x.notifyStop = r.flag(), x.flushAfter = r.flag();
        uint32_t n = r.u32();
        for (uint32_t i = 0; i < n && !r.bad; i++) x.notifiers.push_back(r.str());
        x.randomized = r.flag(), x.children = r.u32(), x.current = r.i32();
        return x;
    }

    // the trace diffs' listed sound ends are read as the run goes (BLOOMOO_SOUNDENDS): a state of such a run has
    // how far, after the players (the trace mode tail, below); a run without it neither writes nor reads one
    static bool traceMode() {
        const char* f = std::getenv("BLOOMOO_SOUNDENDS");
        return f && *f;
    }

    static void save(SaveCtx& c, Writer& w) {
        SoundManager& m = c.rt.sounds();
        PlayerNames& names = StateIo::names(c);
        std::vector<Rec> recs;
        for (size_t i = 0; i < m.list_.size(); i++) {
            SoundPlayer* p = m.list_[i];
            auto it = names.names.find(p);
            if (it == names.names.end()) {
                c.notSerialized("a sound player nobody names (" + (p->fileName.empty() && p->pcm_ ? p->pcm_->source : p->fileName) + ")");
                continue;
            }
            Rec r = of(c, *p, it->second);
            r.managed = true;
            r.owned = m.owned_[i];
            recs.push_back(std::move(r));
        }
        uint32_t managed = (uint32_t)recs.size();
        for (auto& [name, p] : names.list)
            if (std::find(m.list_.begin(), m.list_.end(), p) == m.list_.end()) recs.push_back(of(c, *p, name));
        w.u32((uint32_t)recs.size());
        w.u32(managed);
        for (auto& r : recs) put(w, r);
        if (!traceMode()) return;
        auto taken = traceEndsTaken();
        w.u32((uint32_t)taken.size());
        for (auto& [key, n] : taken) w.str(key), w.u32(n);
        std::vector<std::string> ended;
        for (auto& [name, p] : names.list)
            if (p->traceEnded_) ended.push_back(name);
        w.u32((uint32_t)ended.size());
        for (auto& n : ended) w.str(n);
    }

    static void load(LoadCtx& c, Reader& r) {
        SoundManager& m = c.rt.sounds();
        uint32_t count = r.u32(), managed = r.u32();
        std::vector<Rec> recs;
        for (uint32_t i = 0; i < count && !r.bad; i++) recs.push_back(get(r));
        if (r.bad) return;
        // the trace mode tail: a state of a run under BLOOMOO_SOUNDENDS loads only into one
        std::vector<std::pair<std::string, uint32_t>> taken;
        std::vector<std::string> ended;
        if (!r.done()) {
            uint32_t n = r.u32();
            for (uint32_t i = 0; i < n && !r.bad; i++) {
                std::string key = r.str();
                taken.push_back({key, r.u32()});
            }
            n = r.u32();
            for (uint32_t i = 0; i < n && !r.bad; i++) ended.push_back(r.str());
            if (r.bad) return;
            if (!traceMode()) return c.notSerialized("a state of a run under BLOOMOO_SOUNDENDS, in a run without it");
        } else if (traceMode()) {
            return c.notSerialized("a run under BLOOMOO_SOUNDENDS, from a state of a run without it");
        }
        if (traceMode() && !traceEndsTake(taken))
            return c.notSerialized("a state of a run under BLOOMOO_SOUNDENDS with more ends taken than its trace has");
        forgetPlayerNames(c);
        PlayerNames& names = StateIo::names(c);
        // the same players on both sides, by name
        std::unordered_map<std::string, const Rec*> saved;
        for (auto& x : recs) saved[x.name] = &x;
        bool same = true;
        // (on changed game data the players are the changed scripts': other ones than the state's keep the start's
        // sounds, said nowhere)
        auto differ = [&](const std::string& what) {
            if (!c.dataChanged) c.notSerialized(what);
            same = false;
        };
        for (auto& x : recs)
            if (!names.byName.count(x.name)) differ("a sound player made at run time (" + x.name + ")");
        for (SoundPlayer* p : m.list_)
            if (!names.names.count(p)) differ("a sound player nobody names (" + p->fileName + ")");
        for (auto& [name, p] : names.list)
            if (!saved.count(name)) differ("a sound player removed at run time (" + name + ")");
        if (!same) return;
        // the manager's list in the saved order; a freed CSound4 is in no list
        std::vector<SoundPlayer*> list;
        std::vector<bool> owned;
        for (uint32_t i = 0; i < count; i++) {
            const Rec& x = recs[i];
            SoundPlayer* p = names.byName[x.name];
            bool was = std::find(m.list_.begin(), m.list_.end(), p) != m.list_.end();
            if (i < managed) {
                if (!was && !p->freed_ && !p->manager_) {
                    c.notSerialized("a sound player that is in the manager's list in the state and outside it after the start (" + x.name + ")");
                    return;
                }
                p->manager_ = &m;
                list.push_back(p);
                owned.push_back(x.owned);
            } else if (was) {
                if (!x.freed) {
                    c.notSerialized("a sound player that left the manager's list (" + x.name + ")");
                    return;
                }
                p->manager_ = nullptr;
            }
        }
        m.list_ = std::move(list);
        m.owned_ = std::move(owned);
        for (auto& x : recs) into(c, x, *names.byName[x.name]);
        for (auto& n : ended)
            if (auto it = names.byName.find(n); it != names.byName.end()) it->second->traceEnded_ = true;
    }

    static void into(LoadCtx& c, const Rec& x, SoundPlayer& p) {
        // (changed game data: a sound of other files keeps what the start made of it)
        if (x.randomized != p.randomized_ || x.children != p.randomChildren_.size()) {
            if (c.dataChanged) return;
            c.why.set(Refusal::GameChanged, "this state has the sound " + x.name + " with " + std::to_string(x.children) + " sounds to pick from, the game has " +
                                                std::to_string(p.randomChildren_.size()));
            return;
        }
        // the file: the started game's, or the one a LOAD gave it since
        if (!x.hasPcm) {
            p.pcm_.reset();
        } else {
            auto pcm = !p.pcm_ || p.pcm_->source != x.source ? c.rt.resources().sound(x.source) : p.pcm_;
            // the file gone or another sound now (changed game data): the player as the start made it
            if (!pcm || pcm->frames() != x.frames || pcm->rate != x.rate || pcm->channels != x.channels) return;
            p.pcm_ = pcm;
        }
        p.active = x.active, p.freed_ = x.freed;
        p.fileName = x.fileName;
        p.buffer_ = x.buffer, p.bufPlaying_ = x.playing, p.bufLooping_ = x.looping;
        p.bufVol_ = x.bufVol, p.bufPan_ = x.bufPan, p.bufFreq_ = x.bufFreq, p.state_ = x.state;
        p.start_ = x.start, p.startFrame_ = x.startFrame, p.keptPos_ = x.keptPos;
        // the voice itself comes back under this id with AUDI; a run with no mixer holds none
        p.voice_ = p.mixer_ ? x.voice : 0;
        p.volumeCb_ = x.volume, p.panCb_ = x.pan, p.freq_ = x.freq;
        p.notifyStop_ = x.notifyStop, p.flushAfterPlayed_ = x.flushAfter;
        p.traceEnded_ = false;
        p.randomCurrent_ = x.current >= 0 && (size_t)x.current < p.randomChildren_.size() ? p.randomChildren_[(size_t)x.current].get() : nullptr;
        auto fresh = std::move(p.notifiers_);
        p.notifiers_.clear();
        for (auto& who : x.notifiers) {
            const void* key = nullptr;
            std::function<void(int)> fn;
            bool found = false;
            for (auto& k : kinds())
                if (k.resolve(c, who, p, key, fn)) {
                    found = true;
                    break;
                }
            if (!found) {
                c.notSerialized("a listener of the sound player " + x.name + " that nobody names (" + who + ")");
                continue;
            }
            for (auto& f : fresh)
                if (f.first == key) fn = f.second;
            p.notifiers_.push_back({key, std::move(fn)});
        }
    }
};

std::string playerName(Ctx& c, const SoundPlayer* p) {
    if (!p) return {};
    if (!SoundPlayer::alive(p)) {
        c.notSerialized("a pointer to a sound player that is gone");
        return "?";
    }
    PlayerNames& n = StateIo<SoundManager>::names(c);
    auto it = n.names.find(p);
    if (it != n.names.end()) return it->second;
    c.notSerialized("a sound player nobody names (" + p->fileName + ")");
    return "?";
}

SoundPlayer* playerNamed(LoadCtx& c, const std::string& name) {
    if (name.empty()) return nullptr;
    for (int round = 0; round < 2; round++) {
        PlayerNames& n = StateIo<SoundManager>::names(c);
        auto it = n.byName.find(name);
        if (it != n.byName.end()) return it->second;
        forgetPlayerNames(c);
    }
    c.notSerialized("a sound player made at run time (" + name + ")");
    return nullptr;
}

void registerSoundPlayerState(Registry& reg) {
    SectionIo s;
    s.tag = kSndp;
    s.version = 1;
    s.save = [](SaveCtx& c, Writer& w) { StateIo<SoundManager>::save(c, w); };
    s.load = [](LoadCtx& c, Reader& r) { StateIo<SoundManager>::load(c, r); };
    reg.section(std::move(s));
}

}
