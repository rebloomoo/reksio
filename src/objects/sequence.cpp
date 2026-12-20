#include "objects/sequence.h"

#include <algorithm>

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/animo.h"
#include "objects/archive.h"
#include "objects/behaviour.h"
#include "objects/collections.h"
#include "objects/image.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/sound.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace bloomoo::objects {

// the item's value slot read as a raw dword (rikn / rikwa / riwc / ric CMC_Integer::getValue: +0x50, riu +0x40, risp
// +0x4c; the doubles, bools and strings keep theirs in the same slot: rikn CMC_Double::getValue 0x10052f50 / CMC_Bool
// 0x10045e70 / CMC_String 0x1008fb60, riwc 0x10067840 / 0x10056900, ric 0x10062610 / 0x10051450, riu 0x10048cd0 /
// 0x10041210 / 0x1006f2c0, risp's bool and string 0x1002c2f0 / 0x1003d4a0). an INTEGER gives its value, a DOUBLE the
// low dword of its bits, a STRING the CXString's first dword, its vftable. not deterministic, so not modelled: a
// BOOL's three bytes past its value byte (CMC_Bool ctor riwc 0x10056340 writes the byte only, the rest is the heap
// operator new gave) and risp's DOUBLE, whose double sits at +0x50 (CMC_Double::getValue 0x1002fc10) and whose +0x4c
// no ctor writes; those keep the converted number
int seqArrayItemRaw(const script::Value& item) {
    using script::VType;
    switch (item.type) {
    case VType::Int: return item.i;
    case VType::Dbl:
        if (engine::game().varDoublePastSlot) break;
        {
            uint64_t bits = 0;
            std::memcpy(&bits, &item.d, sizeof bits);
            return (int)(uint32_t)bits;
        }
    case VType::Str:
        if (engine::game().cxStringVftable) return (int)engine::game().cxStringVftable;
        break;
    default: break;
    }
    return item.toInt();
}

static uint64_t gCrtDraws = 0;

// rand() of the running game's crt (engine/crt.h: msvcr80 for rikn and rikwa). BLOOMOO_TRACERAND=1
// (with BLOOMOO_DLLTRACE) prints each draw as the traced original does (patch_dll.py --trace-rand)
int crtRand() {
    gCrtDraws++;
    int r = engine::game().crt->rand();
    static const bool trace = std::getenv("BLOOMOO_TRACERAND") != nullptr;
    if (trace && dllTraceOn()) {
        char b[16];
        std::snprintf(b, sizeof b, "%08x", (unsigned)r);
        dllTrace("rnd", b);
    }
    return r;
}

void seedCrtRand(uint32_t seed) { engine::game().crt->srand(seed); }
uint32_t crtSeed() { return engine::game().crt->state(); }
uint64_t crtDraws() { return gCrtDraws; }
void setCrtDraws(uint64_t n) { gCrtDraws = n; }

// ---- SeqNode ------------------------------------------------------------------

std::string SeqNode::lookupEvent(const std::string& ev) const {
    for (auto& e : events)
        if (script::equalsIgnoreCase(e.first, ev)) return e.second;
    return "";
}

void SeqNode::setEventParameter(const std::string& ev, const std::string& par) {
    for (auto& e : events)
        if (e.first == ev) {
            e.second = par;
            return;
        }
}

void SeqNode::playEvent(const std::string& ev) {
    // riu's CPlayable::play(CXString) 0x10086890: no stop(false) first (+0x54 the event, +0x18 1, +0x34 the parameter,
    // vt 0x2c)
    if (!engine::game().seqOps) stop(false);
    lastEvent = ev;
    // +0x1c = 1 before play(): a group that then starts nothing still reads as playing
    playingFlag = true;
    paused = false;
    parameter = lookupEvent(ev);
    play();
}

// ---- SeqGroup (CSequencedPlayable) ---------------------------------------------

SeqGroup::SeqGroup(engine::AnimationManager* am) : am_(am) {
    if (am_) am_->add(this);
}

SeqGroup::~SeqGroup() {
    if (am_) am_->remove(this);
}

// CSequencedPlayable::addChild 0x1000411a: appended (twice when added twice), setParent
// (+0x78); it becomes the notifier when it starts the child
void SeqGroup::addChild(SeqNode* c) {
    children.push_back(c);
    c->parent = this;
}

SeqNode* SeqGroup::find(const std::string& n) {
    if (script::equalsIgnoreCase(name, n)) return this;
    for (auto& c : children)
        if (SeqNode* f = c->find(n)) return f;
    return nullptr;
}

void SeqGroup::each(const std::function<void(SeqNode*)>& fn) {
    fn(this);
    for (auto& c : children) c->each(fn);
}

// setNotifier 0x10004cbe: the child's +0x80 is this group
void SeqGroup::observe(SeqNode* c) {
    c->observerOf = this;
    c->observer = [this](SeqNode* n, int code) {
        if (code == 3) childFinished(n);
    };
}

// setParameter, setNotifier(this), play, then accure 0x10001659: setVolume, setPanning and a
// positive setFrequency through the child's vtable (a speaking child uses them on its next
// play, a CSound4 at once)
void SeqGroup::start(SeqNode* c) {
    c->parameter = parameter;
    observe(c);
    c->play();
    c->setVolume(volumeCb);
    c->setPanning(panCb);
    if (freq > 0) c->setFrequency(freq);
}

// a parameter character picks a child: '1'.. -> 0.., 'A'.. -> 9.., then lower case (movsx)
int seqParamIndex(signed char c) {
    if (c <= '9') return c - 0x31;
    if (c <= 'Z') return c - 0x38;
    return c - 0x3e;
}

void SeqGroup::play() {
    if (auto* r = engine::game().seqOps) return (this->*r->groupPlay)();
    notify(1);
    if (mode == 1) {
        // the start loop runs on while the child just started does not wait (+0x38, WAIT = FALSE)
        current = 0;
        if (children.empty()) return;
        counter = -1;
        while (true) {
            if (counter >= 0) current++;
            SeqNode* c = children[current];
            start(c);
            bool wait = c->waitMode;
            counter++;
            if (counter >= (int)children.size() - 1 || wait) break;
        }
    } else if (mode == 2) {
        if (children.empty()) return;
        current = crtRand() % (int)children.size();
        start(children[current]);
        counter++;
    } else if (mode == 3) {
        if (parameter.empty()) return;
        int i = seqParamIndex((signed char)parameter[0]);
        if (i < 0 || i >= (int)children.size()) return;
        // CSequencedPlayable::getParameter 0x100077c5: Right(len - 1)
        parameter = parameter.substr(1);
        start(children[i]);
        current = i;
    } else {
        return;
    }
    playingFlag = true;
}

void SeqGroup::stop(bool n) {
    if (auto* r = engine::game().seqOps) return (this->*r->groupStop)(n);
    if (current == -1 || !playingFlag) return;
    playingFlag = false;
    if (current < (int)children.size()) children[current]->stop(n);
}

void SeqGroup::pause() {
    if (auto* r = engine::game().seqOps) return (this->*r->groupPause)();
    if (!playingFlag || current <= -1) return;
    if (current < (int)children.size()) children[current]->pause();
    paused = true;
}

void SeqGroup::resume() {
    if (auto* r = engine::game().seqOps) return (this->*r->groupResume)();
    if (!paused || current <= -1) return;
    if (current < (int)children.size()) children[current]->resume();
    paused = false;
}

void SeqGroup::setVisibility(bool v) {
    for (auto& c : children)
        if (c->isVisible() != v) c->setVisibility(v);
    visibleFlag = v;
}

SeqNode* SeqGroup::getPlaying() {
    if (!playingFlag || current == -1 || current >= (int)children.size()) return nullptr;
    return children[current]->getPlaying();
}

// "" or the own name: the playing child's name (a group child asked in turn); another name:
// the first group child that answers it
std::string SeqGroup::lastPlayedEvent(const std::string& n) {
    if (!playingFlag || current == -1 || current >= (int)children.size()) return "";
    if (n.empty() || n == name) {
        SeqNode* c = children[current];
        if (c->type() == 7) return static_cast<SeqGroup*>(c)->lastPlayedEvent("");
        return c->name;
    }
    std::string r;
    for (auto& c : children) {
        if (c->type() != 7) continue;
        r = static_cast<SeqGroup*>(c)->lastPlayedEvent(n);
        if (!r.empty()) break;
    }
    return r;
}

// get(name): the path = the event parameter for name (0x100de1c0, case blind); while the path's
// length is above 0 and the current playable's vt 0x6c is 7: its mode (+0x50) 1 or 2: the
// current = its first child (+0x88's +0x14[0], no count test), the path kept; mode 3: the path's
// first byte, MOVSX: up to '9' (signed, so the bytes from 0x80 too) c - 0x31, up to 'Z' c - 0x38,
// above c - 0x3e; below the child count (+0x88's +0x1c, a signed JGE): the current = that child,
// the path = Right(1). mode 0 or below, above 3, or an index past the children: nothing changes
// and the loop never ends (strict spins, the guard returns the current playable). a '0' or a byte
// below it gives a negative index that passes the test and reads before the child array, and
// mode 1 or 2 with no child reads an empty array: strict stops, the guard returns the current
// playable. returns the current playable
SeqNode* SeqGroup::get(const std::string& n) {
    if (auto* f = engine::game().seqGet) return f(*this, n);
    std::string path = lookupEvent(n);
    SeqNode* cur = this;
    while (!path.empty() && cur->type() == 7) {
        auto* g = static_cast<SeqGroup*>(cur);
        int m = g->mode;
        if (m >= 1 && m <= 2) {
            if (g->children.empty()) {
                if (strictMode()) strictCrash("CSequencedPlayable::get 0x100dfcf0 (the first child of an empty array)");
                return cur;
            }
            cur = g->children[0];
            continue;
        }
        if (m == 3) {
            int c = (signed char)path[0];
            int idx = c <= 0x39 ? c - 0x31 : c <= 0x5a ? c - 0x38 : c - 0x3e;
            if (idx < (int)g->children.size()) {
                if (idx < 0) {
                    if (strictMode()) strictCrash("CSequencedPlayable::get 0x100dfcf0 (an index before the child array)");
                    return cur;
                }
                cur = g->children[idx];
                path = script::fromIndex(path, 1);
                continue;
            }
        }
        if (strictMode()) {
            std::fprintf(stderr, "strict mode: the original hangs in CSequencedPlayable::get 0x100dfcf0 here\n");
            volatile bool spin = true;
            while (spin) {
            }
        }
        return cur;
    }
    return cur;
}

// getAllAnimations: a new CXArray(0x65, 0.75); every child of +0x88: a sequence (vt 0x6c 7): its
// own list (recursion), each one not yet in (vt 0x4c) added (vt 0x2c), that list deleted; then a
// type 2 child itself, a type 6 (CSimpleAnimation) its animation +0x8c, a type 5
// (CSpeakingAnimation) getAnimation +0x90, each added when not in yet, null included. the port's
// trees have no type 2 node (a playable CAnimo given as a child)
std::vector<Animo*> SeqGroup::getAllAnimations() {
    std::vector<Animo*> out;
    auto add = [&](Animo* a) {
        if (std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
    };
    for (SeqNode* c : children) {
        if (c->type() == 7)
            for (Animo* a : static_cast<SeqGroup*>(c)->getAllAnimations()) add(a);
        if (c->type() == 6) add(static_cast<SeqAnimoEvent*>(c)->animo);
        else if (c->type() == 5) add(static_cast<SeqSpeaking*>(c)->animation());
    }
    return out;
}

void SeqNode::seek(int) {
    if (strictMode()) strictCrash("CPlayable vt 0x70 (_purecall 0x1015b140)");
}

std::vector<SeqNode*> SeqGroup::getAllOfType(int t) {
    std::vector<SeqNode*> out;
    auto add = [&](SeqNode* n) {
        if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    };
    for (SeqNode* c : children) {
        if (c->type() == 7) {
            for (SeqNode* n : static_cast<SeqGroup*>(c)->getAllOfType(t)) add(n);
        } else if (c->type() == t) {
            add(c);
        }
    }
    return out;
}

void SeqGroup::seek(int i) {
    if (auto* r = engine::game().seqOps) return (this->*r->groupSeek)(i);
    const int n = (int)children.size();
    if (current < 0 || current >= n) {
        if (strictMode()) strictCrash("CSequencedPlayable::seek 0x100e0720 (+0x8c outside the children)");
    } else {
        children[(size_t)current]->stop(true);
    }
    switch (i) {
    case -4: current = current < n - 1 ? current + 1 : -1; break;
    case -3: current = current - 1; break;
    case -2: current = n - 1; break;
    case -1: current = 0; break;
    default: current = i; break;
    }
    if (current == -1) return;
    if (current < 0 || current >= n) {
        if (strictMode()) strictCrash("CSequencedPlayable::seek 0x100e0720 (a child past the array)");
        return;
    }
    SeqNode* c = children[(size_t)current];
    observe(c);
    c->play();
    c->setVolume(volumeCb);
    c->setPanning(panCb);
    if (freq > 0) c->setFrequency(freq);
}

void SeqGroup::setPosition(int x, int y) {
    for (SeqNode* c : children) c->setPosition(x, y);
}

void SeqSpeaking::setPosition(int x, int y) {
    if (!animo_) {
        if (strictMode()) strictCrash("CSpeakingAnimation::setPosition 0x100e13c0 (+0x90 null)");
        return;
    }
    animo_->setGlobalPosition(x, y);
}

void SeqSpeaking::move(int dx, int dy) {
    if (animo_) animo_->move(dx, dy);
}

void SeqGroup::alwaysOnTop() {
    for (SeqNode* c : children) c->alwaysOnTop();
}

void SeqSpeaking::alwaysOnTop() {
    if (animo_) eng_.canvas().setFlags(animo_, 1);
}

void SeqWav::seek(int) {
    if (strictMode()) strictCrash("CSound4::seek 0x100eda20 (the buffer's SetCurrentPosition, not kept here)");
}

namespace {
// an animation of the list is null (a speaking node with no animation): the dll calls its vtable
bool nullAnimation(Animo* a, const char* fn) {
    if (a) return false;
    if (strictMode()) strictCrash(fn);
    return true;
}
}  // namespace

// getPosition(which): (0, 0); getAllAnimations; which 1: the first animation's GetPosition (vt
// 0xd8); else the first whose CPlayable side (+0x158) answers isPlaying (vt 0x64): its
// GetPosition; none or no animation: (0, 0). the list is never deleted (a leak, no port effect)
std::pair<int, int> SeqGroup::getPosition(int which) {
    std::pair<int, int> p{0, 0};
    auto list = getAllAnimations();
    if (list.empty()) return p;
    if (which == 1) {
        if (nullAnimation(list[0], "CSequencedPlayable::getPosition 0x100e0020 (a null animation)")) return p;
        return {list[0]->drawnX(), list[0]->drawnY()};
    }
    for (Animo* a : list) {
        if (nullAnimation(a, "CSequencedPlayable::getPosition 0x100e0020 (a null animation)")) return p;
        if (a->isPlaying()) return {a->drawnX(), a->drawnY()};
    }
    return p;
}

// getBoundingBox(which): the rect 0; the same choice, GetBoundingBox (vt 0xe8); the list deleted
void SeqGroup::move(int dx, int dy) {
    for (Animo* a : getAllAnimations()) {
        if (nullAnimation(a, "CSequencedPlayable::move 0x100e0a00 (a null animation)")) continue;
        a->move(dx, dy);
    }
}

gfx::Rect SeqGroup::getBoundingBox(int which) {
    gfx::Rect r{};
    auto list = getAllAnimations();
    if (list.empty()) return r;
    if (which == 1) {
        if (nullAnimation(list[0], "CSequencedPlayable::getBoundingBox 0x100dff00 (a null animation)")) return r;
        return list[0]->boundingBox();
    }
    for (Animo* a : list) {
        if (nullAnimation(a, "CSequencedPlayable::getBoundingBox 0x100dff00 (a null animation)")) return r;
        if (a->isPlaying()) return a->boundingBox();
    }
    return r;
}

// CSequencedPlayable::next 0x100e0870: the group's own playing bit is not tested, so a group
// stopped after CAnimationManager::domodal marked it due still moves on to its next child
void SeqGroup::next() {
    if (auto* r = engine::game().seqOps) return (this->*r->groupNext)();
    if (paused) return;
    if (current < 0 || current >= (int)children.size()) return;
    SeqNode* c = children[current];
    if (c->isPlaying()) return;
    if (mode == 1) {
        if (counter < (int)children.size() - 1) {
            parameter = c->parameter;
            current++;
            start(children[current]);
            counter++;
            return;
        }
        stop(true);
    } else if (mode == 2) {
        stop(false);
    }
}

void SeqGroup::childFinished(SeqNode*) {
    // riu's CSequencedPlayable::onPlayableFinished 0x1008ddc0 (the observer side's 0x10067e40 jumps there): false,
    // nothing else; a riu group sets no such observer (startRiu)
    if (engine::game().seqOps) return;
    if (paused) return;
    if (playingFlag) {
        if (mode == 1) next();
        else stop(false);
    }
    if (mode == 1 && playingFlag) return;
    notify(3);
}

// ---- the default unit's CResourcesManager -------------------------------------------

std::shared_ptr<void> UnitResources::get(const std::string& name, char kind) {
    for (auto it = list_.begin(); it != list_.end(); ++it) {
        if (!script::equalsIgnoreCase(it->name, name)) continue;
        auto r = it->res.lock();
        if (!r) {
            // nobody holds it any more: gone as if flushed
            list_.erase(it);
            return nullptr;
        }
        if (it->kind != kind) {
            // the caller would use the other type's object
            if (strictMode()) strictCrash("CResourcesManager::get 0x100def50 (other type)");
            return nullptr;
        }
        // riu's get(CXString) 0x1008cba0: the name through CXString::Lower against the CXPair keys (lowered by the
        // CXPair ctor 0x100a6020), the pair's resource (+0x18) returned with no use count; a pair holding null goes on
        // to the child managers (+0x10), and a unit's manager has none (add(CResourcesManager*) 0x1008c9b0 is called
        // only by CUnit6::CUnit6 0x1009ec8d, on the application's manager)
        if (engine::game().seqOps) return r;
        it->uses++;
        return r;
    }
    return nullptr;
}

void UnitResources::touch(const std::string& name) {
    for (auto it = list_.begin(); it != list_.end(); ++it) {
        if (!script::equalsIgnoreCase(it->name, name)) continue;
        if (it->res.expired()) {
            list_.erase(it);
            return;
        }
        // riu's get 0x1008cba0 counts nothing
        if (engine::game().seqOps) return;
        it->uses++;
        return;
    }
}

// an entry whose object is gone: its holders let it go first in the dll (and the list is per
// engine here, a new object can sit where a gone one was)
void UnitResources::prune() {
    list_.erase(std::remove_if(list_.begin(), list_.end(), [](const Entry& e) { return e.res.expired(); }), list_.end());
}

void UnitResources::add(const std::string& name, char kind, std::shared_ptr<void> res) {
    prune();
    // riu's add(CFileResolver*) 0x1008c9c0: a resource whose file name is empty is not listed
    if (engine::game().seqOps && name.empty()) return;
    list_.push_back({name, kind, res, res.get(), 1});
}

void UnitResources::insertAt(const std::string& name, char kind, std::shared_ptr<void> res, int at) {
    prune();
    if (name.empty()) return;
    if (at < 0 || at > (int)list_.size()) {
        // past the count the pair lands outside the elements (before the slots for a negative index), and the next
        // walk of the list reads the slot it left
        if (strictMode()) strictCrash("CResourcesManager::insertAt 0x1008ca70 (an index outside the list)");
        return;
    }
    list_.insert(list_.begin() + at, Entry{name, kind, res, res.get(), 1});
}

// the graphic of an entry, for the ones a ~CButton deleted (freedgfx.h)
static const gfx::Drawable* entryGfx(char kind, const void* p) {
    if (kind == 'A') return static_cast<const Animo*>(p);
    if (kind == 'I') return static_cast<const Image*>(p);
    return nullptr;
}

bool UnitResources::remove(const void* res) {
    prune();
    if (engine::game().seqOps) {
        // riu's remove(CFileResolver*) 0x1008cb30: no use count, the first entry of that resource is taken off the
        // list (CXVector vt 0x38) and its CXPair deleted; the resource itself is not
        for (auto it = list_.begin(); it != list_.end(); ++it)
            if (it->ptr == res) {
                list_.erase(it);
                break;
            }
        return false;
    }
    for (auto it = list_.begin(); it != list_.end(); ++it)
        if (it->ptr == res) {
            if (--it->uses != 0) return false;
            // found by its pointer; at 0 vt 0x28, then hide (vt 0xa4), >> and delete, on it
            touchFreedGfx(entryGfx(it->kind, it->ptr),
                          "CResourcesManager::remove 0x100df0d0 (vt 0x28 of a resource ~CButton 0x100a3130 deleted)");
            list_.erase(it);
            return true;
        }
    return false;
}

void UnitResources::forget(const void* res) {
    list_.erase(std::remove_if(list_.begin(), list_.end(), [res](const Entry& e) { return e.ptr == res; }), list_.end());
}

bool UnitResources::contains(const void* res) const {
    for (auto& e : list_)
        if (e.ptr == res && !e.res.expired()) return true;
    return false;
}

int UnitResources::uses(const void* res) const {
    for (auto& e : list_)
        if (e.ptr == res && !e.res.expired()) return e.uses;
    return 0;
}

void UnitResources::flush(engine::Engine& eng) {
    // the dll deletes each entry's resource (vt 0 (1)) in list order
    for (auto& e : list_)
        if (!e.res.expired())
            touchFreedGfx(entryGfx(e.kind, e.ptr),
                          "CResourcesManager::flush 0x100df1b0 (delete of a resource ~CButton 0x100a3130 deleted)");
    for (auto& e : list_)
        if (e.kind == 'A') {
            if (auto r = e.res.lock()) eng.canvas().remove(static_cast<Animo*>(r.get()));
        } else if (e.kind == 'I') {
            if (auto r = e.res.lock()) eng.canvas().remove(static_cast<Image*>(r.get()));
        }
    list_.clear();
}

// one per engine (the global default unit); entries of a gone engine are expired
static std::map<engine::Engine*, UnitResources>& unitMap() {
    static std::map<engine::Engine*, UnitResources> m;
    return m;
}

UnitResources& unitResources(engine::Engine& eng) { return unitMap()[&eng]; }

void resetSequenceStatics() {
    gCrtDraws = 0;
    unitMap().clear();
}

void flushUnitResources(engine::Engine& eng) { unitResources(eng).flush(eng); }

// CSound4(window, name, true, false) 0x10002ce3 for the trees: FLUSHAFTERPLAYED set, the buffer
// with the first Play. the file is the name as given; a name without an extension gets ".WAV"
// (not found in the dll's open path, the game's WAVFN values have none); the path is already
// getWAVPath's (resolveSoundFX), opened as it is
std::shared_ptr<engine::SoundPlayer> seqNewSound(engine::Engine& eng, const std::string& path) {
    auto p = std::make_shared<engine::SoundPlayer>(eng.clock(), eng.mixer(), &eng.sounds());
    std::string f = path;
    size_t slash = f.find_last_of("\\/");
    if (f.find('.', slash == std::string::npos ? 0 : slash) == std::string::npos) f += ".WAV";
    p->setFile(eng.resources().sound(f));
    p->setFlushAfterPlayed(true);
    return p;
}

// ---- SeqSpeaking (CSpeakingAnimation) ---------------------------------------------

// CSpeakingAnimation 0x1000127b: window, resources manager (+0x94); flags clear
SeqSpeaking::SeqSpeaking(engine::Engine& eng, Container* scene, std::shared_ptr<SeqResources> res)
    : eng_(eng), scene_(scene), res_(std::move(res)) {}

// ~CSpeakingAnimation 0x100e0b20: off the CMC_Animo's list (+0xa0), not listening to the
// animation, the sound: a resources one (+0xa4 clear and listed) is not listened to and given
// back (remove 0x10005d2b), a scene SOUND's only not listened to
SeqSpeaking::~SeqSpeaking() {
    // the dll takes it off +0xa0 only, the last scene ANIMO: an earlier one keeps the freed node
    auto listed = listedOn_;
    for (Animo* a : listed) {
        // riu has no CMC_Animo list (no addSeq): nothing there can reach the freed node
        if (strictMode() && a != sceneAnimo_ && !engine::game().seqOps) a->seqFreed(this);
        else a->removeSeq(this);
    }
    if (animo_) animo_->removeObserver(this);
    for (Animo* a : stillObserved_) a->removeObserver(this);
    // a node that outlives its scene SOUND (held from a parent container): the dll takes its
    // notifier off the freed player
    if (sound_ && !engine::SoundPlayer::alive(sound_) && strictMode())
        strictCrash("~CSpeakingAnimation 0x100e0b20 (freed sound)");
    if (sound_ && engine::SoundPlayer::alive(sound_)) {
        UnitResources& ur = unitResources(eng_);
        // riu's ~CSpeakingAnimation 0x100924c0 frees only the prefix: nothing goes back to the resources
        if (!sceneSound_ && ur.contains(sound_) && !engine::game().seqOps) {
            sound_->removeNotifier(this);
            ur.remove(sound_);
        } else {
            sound_->removeNotifier(this);
        }
    }
}

void SeqSpeaking::listOn(Animo* a) {
    if (std::find(listedOn_.begin(), listedOn_.end(), a) == listedOn_.end()) listedOn_.push_back(a);
}

void SeqSpeaking::unlistFrom(Animo* a) {
    listedOn_.erase(std::remove(listedOn_.begin(), listedOn_.end(), a), listedOn_.end());
    stillObserved_.erase(std::remove(stillObserved_.begin(), stillObserved_.end(), a), stillObserved_.end());
}

std::string SeqSpeaking::withPrefix(const char* tail) const {
    std::string s = prefix;
    if (!s.empty()) s += "_";
    return s + tail;
}

// setAnimation 0x100012df: the old scene animo is not listened to any more; an object of the
// scene by that name gives its CAnimo (getAnimo 0x100063f2; CMC_Animo::addSeq is not kept);
// with none and no animation yet, the resources' file of that name or a new CAnimo of it,
// put on the screen at 1000 unless the name is PIXEL.ANN (case blind)
// 0x100012df: a file animation (+0xa0 clear) is not listened to any more; +0xa0 cleared (the
// old CMC_Animo keeps this one in its list); a scene object by that name gives its CAnimo
// (getAnimo 0x100063f2), which takes this one into its list (addSeq 0x1000702c) for LOAD's
// substAnimation; with none and no animation yet the unit's resources by that name (get
// 0x10004f66) or a new CAnimo added to them, then put on the screen at 1000 unless PIXEL.ANN
void SeqSpeaking::setAnimation(const std::string& n) {
    if (auto* r = engine::game().seqOps) return (this->*r->speakSetAnimation)(n);
    animoName = n;
    if (!sceneAnimo_ && animo_) animo_->removeObserver(this);
    sceneAnimo_ = nullptr;
    if (scene_)
        if (Object* o = scene_->getObject(n)) {
            auto* a = dynamic_cast<Animo*>(o);
            // getAnimo on another type reads a foreign field
            if (!a && strictMode()) strictCrash("CMC_Animo::getAnimo 0x1002df00 (not an ANIMO)");
            if (a) {
                // +0x90 is +0x58 of the object, null with no player: the resources below then
                animo_ = a->hasPlayer() ? a->player() : nullptr;
                // substAnimation 0x10005114: +0x90 the new CAnimo (its +0x58)
                listOn(a);
                // substAnimation(0) clears +0x90 and +0xa0 whichever animation they hold. the notifier stays on
                // a surviving one, which the dll then never takes off; here the destructor does
                a->addSeq(this, [this, a]() { animo_ = a->player(); }, [this, a]() {
                    if (animo_ && animo_ != a) stillObserved_.push_back(animo_);
                    animo_ = nullptr;
                    sceneAnimo_ = nullptr;
                    unlistFrom(a);
                });
                sceneAnimo_ = a;
            }
        }
    setAnimationFile(n);
}

// the file part of setAnimation (0x100012df, riu 0x10092500): with no animation yet, the unit's resources by that
// name or a new CAnimo added to them, then put on the screen at 1000 unless the name is PIXEL.ANN (case blind)
void SeqSpeaking::setAnimationFile(const std::string& n) {
    if (animo_ || !res_) return;
    UnitResources& ur = unitResources(eng_);
    auto a = std::static_pointer_cast<Animo>(ur.get(n, 'A'));
    if (a && a->container()) {
        // the player of a scene ANIMO (listed by CMC_Animo::load): this node is not in its +0x68
        // list, but it must not outlive the object here
        Animo* sa = a.get();
        listOn(sa);
        sa->addSeq(this, nullptr, [this, sa]() {
            if (animo_ == sa) animo_ = nullptr;
            unlistFrom(sa);
        });
    }
    if (!a) {
        a = std::make_shared<Animo>(scene_, nullptr);
        a->plainCAnimo = true;
        a->setName(n);
        a->loadFile(n, true);
        ur.add(n, 'A', a);
    }
    res_->held.push_back(a);
    animo_ = a.get();
    if (!script::equalsIgnoreCase(n, "PIXEL.ANN")) eng_.canvas().put(animo_, 1000);
}

// listening to a sound: SoundPlayer has one callback, the earlier one keeps running; a dead
// node or a sound it no longer uses is skipped
std::function<void(int)> SeqSpeaking::soundNotifier() {
    std::weak_ptr<int> alive = alive_;
    engine::SoundPlayer* p = sound_;
    return [alive, p, this](int code) {
        if (!alive.expired() && sound_ == p) onSound(code);
    };
}

// CPlayable::addNotifier (once per observer), from play only: apply (N 0x100e0ed0, WC 0x100daa30, C 0x100d15e0) and
// apply(CPlayable*) (N 0x100e0ec0) add none, stop (N 0x100e1120, WC 0x100daea0, C 0x100d1a50) takes it off again
void SeqSpeaking::hookSound() {
    if (!sound_) return;
    sound_->addNotifier(this, soundNotifier());
}

// apply(CXString) 0x10002842: +0xa4 cleared, the old sound dropped; the scene's SOUND of that
// name (getSound 0x10004b01, +0xa4 set), else the resources' wav or a new CSound4(name, true,
// false) added to them; the name is kept (+0x4). setWAVFN 0x100068fc first passes the name
// through the application's file call (vtable 0x3c), CApplication::getWAVPath (resolveSoundFX)
// 0x10002842 (w is already CApplication::getWAVPath 0x10003049 of the WAVFN): +0xa4 cleared;
// the old sound is not listened to and given back to the unit's resources (remove 0x10005d2b,
// whatever it came from); the scene's object of that name gives its CSound4 (getSound
// 0x10004b01, +0xa4 set), else the resources' entry (get 0x10004f66), else a new CSound4(window,
// w, true, false) added to them; the name is kept (+0x4)
void SeqSpeaking::apply(const std::string& w) {
    if (auto* r = engine::game().seqOps) return (this->*r->speakApplyName)(w);
    UnitResources& ur = unitResources(eng_);
    sceneSound_ = false;
    if (sound_ && !engine::SoundPlayer::alive(sound_) && strictMode())
        strictCrash("CSpeakingAnimation::apply (freed sound)");
    if (sound_ && engine::SoundPlayer::alive(sound_)) {
        sound_->removeNotifier(this);
        ur.remove(sound_);
    }
    sound_ = nullptr;
    if (scene_)
        if (Object* o = scene_->getObject(w)) {
            auto* snd = dynamic_cast<Sound*>(o);
            if (!snd && strictMode()) strictCrash("CMC_Sound::getSound 0x1008aa90 (not a SOUND)");
            if (snd) {
                sound_ = snd->player();
                sceneSound_ = true;
            }
        }
    if (!sound_ && res_) {
        auto p = std::static_pointer_cast<engine::SoundPlayer>(ur.get(w, 'S'));
        if (!p) {
            p = seqNewSound(eng_, w);
            ur.add(w, 'S', p);
        }
        res_->held.push_back(p);
        sound_ = p.get();
    }
    wav = w;
}

// apply(CPlayable*) 0x10002bad (N 0x100e0ec0): +0x8c only (+0xa4, the old sound and its notifier as they were)
void SeqSpeaking::apply(engine::SoundPlayer* p) {
    if (auto* r = engine::game().seqOps) return (this->*r->speakApplyPlayer)(p);
    sound_ = p;
}

// CSpeakingAnimation::play 0x100e1a70 (rikwa 0x10007135): without an animation (+0x90) nothing
// more; else playing, and the sound loaded again (CSound4::load, the buffer stop flushed) before
// its volume, panning and frequency
// the sound's addNotifier comes first, before +0x90 is tested (N 0x100e1a70, WC 0x100dac60, C 0x100d1810): a node
// started from its own sound's ONFINISHED handler is added after CPlayable::notify cloned that sound's list (WC
// 0x100ccf60), so it does not hear the finish it was started from (riwc ARCADE SEQBLANK, played from SNDATGOAL's
// ONFINISHED: no ONFINISHED^GADABLANK on the next pass)
void SeqSpeaking::play() {
    if (auto* r = engine::game().seqOps) return (this->*r->speakPlay)();
    notify(1);
    soundStarted_ = false;
    finishing_ = false;
    hookSound();
    if (!animo_) return;
    playingFlag = true;
    animo_->removeObserver(this);
    animo_->addObserver(this, animoObserver());
    if (!sound_) {
        // load on a null +0x8c
        if (strictMode()) strictCrash("CSpeakingAnimation::play 0x100e1a70 (no sound)");
        return;
    }
    sound_->load();
    sound_->setVolume(volumeCb);
    sound_->setPan(panCb);
    if (freq > 0) sound_->setFrequency(freq);
    if (starting) {
        animo_->play(withPrefix("START"), 0);
        if (!animo_->isPlaying()) {
            soundStarted_ = true;
            sound_->play();
            playOnOf();
        }
        return;
    }
    // without STARTING the body (0x100e1a70) calls the sound's setNotifier (vtable 0x2c): a
    // shared CSound4 drops every other listener, a scene SOUND's and other nodes' alike
    soundStarted_ = true;
    sound_->setNotifier(this, soundNotifier());
    sound_->play();
    playOnOf();
}

// talk events are PREFIX_<anything but START/END/STOP>, picked at random while the wav plays.
// CSpeakingAnimation::playOnOf body 0x100e1670: rand() % the event count, at most 10000 draws.
// with a prefix: Left(name, len+1) == prefix + "_" (operator== 0x10005ffb, case sensitive) and
// Right(len+1), the rest, != "START" / "END" / "STOP" (operator!= 0x10003f71, case sensitive),
// a name shorter than len+1 skipped; without one the first char a digit. no match in 10000
// draws plays the last one drawn (KONST_ECZKA: prefix GADA, kret.ann's events are gada_*: the
// dll plays any event, gada_start and gada_stop too)
void SeqSpeaking::playOnOf() {
    if (!sound_ || !sound_->isPlayingBeforeDraw(script::upper(name))) {
        finish();
        return;
    }
    int n = animo_->numEvents();
    // the draw is rand() % the event count with no test (N 0x100e1670, W 0x100e16f0, WC 0x100da080, C 0x100d0c30):
    // an animation with no events divides by 0 after the draw (riu's 0x10092070 the same)
    if (n <= 0) {
        crtRand();
        if (strictMode()) strictCrash("CSpeakingAnimation::playOnOf 0x100e1670 (no events: rand() % 0)");
        return;
    }
    animo_->play(pickTalk(n), 0);
}

// the event playOnOf picks (the body 0x100e1670, riu's 0x10092070 the same loop)
int SeqSpeaking::pickTalk(int n) {
    int pick = 0;
    std::string head = prefix.empty() ? "" : prefix + "_";
    for (int tries = 0; tries < 10000; tries++) {
        int r = crtRand() % n;
        std::string ev = animo_->eventName(r);
        pick = r;
        if (head.empty()) {
            if (!ev.empty() && ev[0] >= '0' && ev[0] <= '9') break;
            continue;
        }
        if (ev.size() < head.size()) continue;
        if (ev.compare(0, head.size(), head) != 0) continue;
        std::string rest = ev.substr(head.size());
        // risp's playOnOf 0x10052460 compares Right(len + 1) with "start", "end" and "stop" as they are (its anns name
        // them in lower case: pixel.ann's gada_start / gada_stop)
        if (engine::game().seqTalkLowerCase) {
            if (rest != "start" && rest != "end" && rest != "stop") break;
            continue;
        }
        if (rest != "START" && rest != "END" && rest != "STOP") break;
    }
    return pick;
}

// finish N 0x100e1410 / W 0x100e1490 / WC 0x100db1e0 / C 0x100d1d50: +0x9a set; the animation playing and visible:
// its CPlayable stopped (vt 0x48), with ENDING PREFIX_END, PREFIX_STOP when that does not play, stop and notify 3
// when neither does (+0x90 tested before END); else stop and notify 3. ric's stop notifies (0x100d1db1 push 1): its
// notify 3 reaches onAnimo at once, which stops the node and notifies 3 before END / STOP start (riu / risp: finishRiu)
void SeqSpeaking::finish() {
    finishing_ = true;
    if (animo_->isPlaying() && animo_->visible) {
        animo_->stop(engine::game().seqSpeakingFinishStopNotifies);
        if (!ending || !animo_) return;
        animo_->play(withPrefix("END"), 0);
        if (animo_->isPlaying()) return;
        animo_->play(withPrefix("STOP"), 0);
        if (animo_->isPlaying()) return;
    }
    stop(false);
    notify(3);
}

void SeqSpeaking::onAnimo(int code) {
    if (code != 3) return;
    if (!soundStarted_) {
        soundStarted_ = true;
        sound_->play();
    }
    if (finishing_) {
        animo_->removeObserver(this);
        stop(false);
        notify(3);
        return;
    }
    playOnOf();
}

// onPlayableFinished 0x10001ee2 (WC 0x100db050): the sound's finish calls finish 0x10004633 whatever +0x9a and
// the playing bit hold (the notifier is there from play to stop); a playOnOf that already found it over (same
// pass) has the END event started again. a node played with no animation listens all the same: finish then
// reads the null +0x90 (N 0x100e1410, WC 0x100db1e0, C 0x100d1d50)
void SeqSpeaking::onSound(int code) {
    if (code != 3) return;
    if (!animo_) {
        if (strictMode()) strictCrash("CSpeakingAnimation::finish 0x100e1410 (no animation)");
        return;
    }
    // trace diffs only: the original's trace has this sound's wavend with no ONFINISHED^NODE in
    // the pass, though its sequence raises them. a CSequencedPlayable::next 0x10005376 found the
    // animation stopped and the sound over in real time and stopped the node, so its notifier
    // was gone when CSoundManager::domodal called OnWAVFinished. next is run for it here, as a
    // pass's next may not be due on the listed pass (10 a second, CPlayable::getFPS 0x10012ac0, the end in real time)
    if (auto* g = dynamic_cast<SeqGroup*>(parent); g && finishSignalled && finishSignalled() &&
        sound_->traceEndSilent(script::upper(name)) && !(animo_ && animo_->isPlaying())) {
        g->next();
        return;
    }
    finish();
}

// CSpeakingAnimation::stop 0x100e1120 (rikwa 0x10004192): the notifiers are removed last, so
// stopping the animo with its notify reaches onAnimo, whose playOnOf finds the sound gone and
// finishes: that is what raises ONFINISHED on a stop with notify once the talking has begun
// (MIOTLY's restart button). the sound: stop(true), or Stop without one, which keeps its finish
// signal armed (+0x90), then Flush. so a node played again at once (PLAY of its sequence while
// it talks, the random pick the same node) has the manager's pass finish its sound: the new
// play's START animation is cut and its END or STOP played, the node done a pass or two later.
// a node whose sound has not started yet: stop(false) on the sound (+0x90 cleared), the
// finish when notifying, stop(false) on the animation (+0x8c and +0x90 unchecked)
void SeqSpeaking::stop(bool n) {
    if (auto* r = engine::game().seqOps) return (this->*r->speakStop)(n);
    bool started = soundStarted_;
    playingFlag = false;
    if (sound_) {
        if (n) sound_->stop(true);
        else sound_->halt();
        sound_->flush();
    }
    if (animo_) {
        if (n) animo_->stop(true);
        else animo_->stopNoNotify();
    }
    // ric's 0x100d1a50 has no such block (no +0x99 read at all)
    if (!started && !engine::game().seqSpeakingStopNoUnstarted) {
        if ((!sound_ || !animo_) && strictMode()) strictCrash("CSpeakingAnimation::stop 0x100e1120 (no animation or sound)");
        if (sound_) sound_->stop(false);
        if (n) notify(3);
        if (animo_) animo_->stop(false);
    }
    if (animo_) animo_->removeObserver(this);
    // the sound's notifier last (N 0x100e1120, WC 0x100daea0, C 0x100d1a50)
    if (sound_) sound_->removeNotifier(this);
}

// riu's pause / resume (vt 0x34 / 0x38) are the empty 0x100a52e0
void SeqSpeaking::pause() {
    if (engine::game().seqOps) return;
    if (sound_) sound_->pause();
    if (animo_) animo_->pause();
}

void SeqSpeaking::resume() {
    if (engine::game().seqOps) return;
    if (sound_) sound_->resume();
    if (animo_) animo_->resume();
}

// the wav or the animation still running (not playing either before the lazy resolve)
bool SeqSpeaking::isPlaying() const {
    return (sound_ && sound_->isPlaying()) || (animo_ && animo_->isPlaying());
}

// the animo's +0x154
bool SeqSpeaking::isVisible() {
    // riu's 0x10092da0: CGraphicsObject::IsVisible on +0x78 with no test
    if (!animo_ && engine::game().seqOps && strictMode()) strictCrash("CSpeakingAnimation::isVisible 0x10092da0 (no animation)");
    return animo_ && animo_->visible;
}

// Visible(v) on the animo (vtable 0x7c), no show / hide
void SeqSpeaking::setVisibility(bool v) {
    if (animo_) animo_->setVisible(v);
}

// ---- SeqAnimoEvent (createSimple, ANIMO / ANN) ---------------------------------------

// ~ 0x10004737: off the CMC_Animo's list (removeSeq 0x1000163b) when it has one (+0x90)
SeqAnimoEvent::~SeqAnimoEvent() {
    if (owner) owner->removeSeq(this);
    // riu's node is listed on another object's player too (createSimple, riu_)
    if (engine::game().seqOps && animo && animo != owner) animo->removeSeq(this);
    if (animo) animo->removeObserver(this);
}

// 0x10004d22: started, the event into the animation's +0x220, CPlayable::play of the animation
// (vtable 0x44), then this one listens to it
void SeqAnimoEvent::play() {
    if (auto* r = engine::game().seqOps) return (this->*r->simplePlay)();
    notify(1);
    if (!animo) return;
    animo->ev = event;
    animo->playCurrent();
    animo->removeObserver(this);
    animo->addObserver(this, animoObserver());
}

std::function<void(int)> SeqAnimoEvent::animoObserver() {
    return [this](int code) { onAnimo(code); };
}

std::function<void(int)> SeqSpeaking::animoObserver() {
    return [this](int code) { onAnimo(code); };
}

// 0x1000199c: playing bit cleared, the animation stopped (argument passed on), not listened to
void SeqAnimoEvent::stop(bool n) {
    // riu's stop (vtable 0x100b7670 slot 0x30, 0x1008e3f0): the animation's CPlayable stop (vt 0x30) with the argument,
    // nothing else (no status, no observer to drop: playRiu adds none); +0x70 not tested
    if (engine::game().seqOps) {
        if (!animo) {
            if (strictMode()) strictCrash("CSimpleAnimation::stop 0x1008e3f0 (no animation)");
            return;
        }
        if (n) animo->stop(true);
        else animo->stopNoNotify();
        return;
    }
    playingFlag = false;
    if (!animo) return;
    if (n) animo->stop(true);
    else animo->stopNoNotify();
    animo->removeObserver(this);
}

// 0x10001591 / 0x1000405c: the animation's pause / resume when there is one
// riu's CSimpleAnimation has CPlayable's empty pause / resume (0x10002500)
void SeqAnimoEvent::pause() {
    if (engine::game().seqOps) return;
    if (animo) animo->pause();
}

void SeqAnimoEvent::resume() {
    if (engine::game().seqOps) return;
    if (animo) animo->resume();
}

// 0x10002897: the animation's isPlaying
// riu's slot 0x4c (0x1008e410): a jump to the animation's isPlaying (vt 0x4c), +0x70 not tested
bool SeqAnimoEvent::isPlaying() const {
    if (!animo && engine::game().seqOps && strictMode()) strictCrash("CSimpleAnimation::isPlaying 0x1008e410 (no animation)");
    return animo && animo->isPlaying();
}

// 0x100062da: the animation's setVisibility
// riu's slot 0x84 (0x1008e420): the animation's setVisibility (vt 0x84), +0x70 not tested
void SeqAnimoEvent::setVisibility(bool v) {
    if (!animo && engine::game().seqOps && strictMode()) strictCrash("CSimpleAnimation::setVisibility 0x1008e420 (no animation)");
    if (animo) animo->setVisible(v);
}

// onPlayableFinished 0x1000685c: not listened to any more, finished, CPlayable's (nothing)
void SeqAnimoEvent::onAnimo(int code) {
    if (code != 3) return;
    animo->removeObserver(this);
    notify(3);
}

// ---- SeqWav (createSimple, WAV: the CSound4) -----------------------------------------

// CPlayable::notify of the CSound4: started (1), finished (3), resumed (4) go to the observers
SeqWav::SeqWav(engine::SoundPlayer* p) : player(p) { player->addNotifier(this, notifier()); }

std::function<void(int)> SeqWav::notifier() {
    std::weak_ptr<int> alive = alive_;
    return [alive, this](int code) {
        if (!alive.expired()) notify(code);
    };
}

SeqWav::~SeqWav() { player->removeNotifier(this); }

// CSound4::setVolume 0x10004755 / setPanning 0x100059f2 / setFrequency 0x1000232e: on the
// buffer, then stored
void SeqWav::setVolume(int cb) {
    player->setVolume(cb);
    volumeCb = cb;
}

void SeqWav::setPanning(int cb) {
    player->setPan(cb);
    panCb = cb;
}

void SeqWav::setFrequency(int hz) {
    player->setFrequency(hz);
    freq = hz;
}

// ---- .seq parsing (CMultimediaSequenceCreator::load 0x100031ca) -------------------------

SeqResources::~SeqResources() = default;

namespace {

// CStringTokenizer 0x100064dd: tokens are runs of non separator bytes, separators collapse;
// the constructor reads the first one ahead, nextToken 0x100015aa hands it out and reads the
// next, hasMoreTokens 0x100035e4 is a non empty one ahead
class Tokenizer {
public:
    Tokenizer(std::string text, std::string seps) : text_(std::move(text)), seps_(std::move(seps)) { ahead_ = get(); }
    std::string next() {
        std::string r = ahead_;
        ahead_ = get();
        return r;
    }
    bool hasMore() const { return !ahead_.empty(); }

private:
    // getToken 0x10003521
    std::string get() {
        std::string t;
        while (pos_ < text_.size()) {
            if (seps_.find(text_[pos_]) != std::string::npos) {
                if (!t.empty()) break;
            } else {
                t += text_[pos_];
            }
            pos_++;
        }
        return t;
    }
    std::string text_, seps_, ahead_;
    size_t pos_ = 0;
};

// CFile mode 1: fopen "r" (text: "\r\n" read as "\n", ^Z ends the file); getLine 0x100047a5 is
// fgets into 0x2800 bytes (buffer cleared first), eof 0x100024f5 is feof
class SeqFile {
public:
    explicit SeqFile(const std::string& raw) {
        for (size_t i = 0; i < raw.size(); i++) {
            if (raw[i] == 0x1a) break;
            if (raw[i] == '\r' && i + 1 < raw.size() && raw[i + 1] == '\n') continue;
            data_ += raw[i];
        }
    }
    // max: the bytes fgets may store before its 0 (risp's CFile::GetLine buffer is 0x400)
    std::string getLine(size_t max = 0x27ff) {
        if (pos_ >= data_.size()) {
            eof_ = true;
            return "";
        }
        size_t start = pos_;
        while (pos_ < data_.size() && pos_ - start < max) {
            if (data_[pos_++] == '\n') return data_.substr(start, pos_ - start);
        }
        if (pos_ >= data_.size()) eof_ = true;
        return data_.substr(start, pos_ - start);
    }
    bool eof() const { return eof_; }

private:
    std::string data_;
    size_t pos_ = 0;
    bool eof_ = false;
};

// _tse_entry (0x38 bytes, CTreeSequenceElements::add(CXString) 0x10003387)
struct Entry {
    std::string name;      // +0x00
    int type = 0;          // +0x10: 1 SIMPLE, 2 SEQUENCE, 3 SPEAKING (setType 0x100057b3)
    std::string fileName;  // +0x14 (setFileName 0x10007702)
    std::string event;     // +0x24 (setEvent 0x10001a5f)
    SeqNode* playable = nullptr;  // +0x34
};

// CTreeSequenceElements 0x100044b2
class Tree {
public:
    Tree(engine::Engine& eng, Container* scene, SeqTree& out, std::function<void(SeqNode*, int)> obs)
        : eng_(eng), scene_(scene), out_(out), obs_(std::move(obs)) {}

    // find 0x10005bff: exact names (operator== 0x10005ffb), first wins
    Entry* find(const std::string& n) {
        for (auto& e : entries_)
            if (e.name == n) return &e;
        return nullptr;
    }
    bool contains(const std::string& n) { return find(n) != nullptr; }  // 0x10007b3a
    void add(const std::string& n) {  // 0x10003387
        Entry e;
        e.name = n;
        entries_.push_back(std::move(e));
    }

    // setType 0x100057b3: exact type names, anything else leaves the type
    void setType(const std::string& n, const std::string& t) {
        Entry* e = find(n);
        if (!e) return;
        if (t == "SIMPLE") e->type = 1;
        else if (t == "SEQUENCE") e->type = 2;
        else if (t == "SPEAKING") e->type = 3;
    }

    // create 0x10005204: by the entry's type, then the sequence as the playable's +0x7c
    // CTreeSequenceElements::create(sequence) N 0x100e2e00 / W 0x100e2e80 (port-rikn-2, from the listing): each
    // entry by its type (createSimple / createSequence / createSpeaking), its playable's +0x7c the sequence. the loop
    // tests the count (+0x1c) for 0, not the index against it, so a tree with entries walks on past its last one: a
    // read past the array, strict stop, the guard ends at the last. unreachable: its stub only from the export table
    void createAll() {
        if (entries_.empty()) return;
        for (Entry& e : entries_) create(&e);
        if (strictMode()) strictCrash("CTreeSequenceElements::create 0x100e2e00 (the walk past the last entry)");
    }

    void create(Entry* e) {
        if (e->type == 1) createSimple(e);
        else if (e->type == 2) e->playable = keep(std::make_unique<SeqGroup>(&eng_.anims()));
        else if (e->type == 3) e->playable = keep(std::make_unique<SeqSpeaking>(eng_, scene_, out_.res));
        if (e->playable) e->playable->sequence = obs_;
    }

    // the entry's playable for a setter that does not check it
    SeqNode* need(Entry* e, const char* fn) {
        if (!e->playable && strictMode()) strictCrash(fn);
        return e->playable;
    }
    SeqSpeaking* speaking(Entry* e, const char* fn) {
        auto* s = dynamic_cast<SeqSpeaking*>(e->playable);
        // the setters call CSpeakingAnimation methods on whatever playable it is
        if (!s && strictMode()) strictCrash(fn);
        return s;
    }

    // setMode 0x10005547: +0x50 of a playable that exists, exact names
    void setMode(const std::string& n, const std::string& m) {
        Entry* e = find(n);
        // riu's 0x1009e030 reads the entry's +0x28 with no test
        if (!e && riu_ && strictMode()) strictCrash("CTreeSequenceElements::setMode 0x1009e030 (no entry)");
        if (!e || !e->playable) return;
        if (m == "SEQUENCE") e->playable->mode = 1;
        else if (m == "RANDOM") e->playable->mode = 2;
        else if (m == "PARAMETER") e->playable->mode = 3;
    }

    // show 0x10005d03 / hide 0x100070ae: SIMPLE and SPEAKING only, CPlayable::show / hide
    // (setVisibility, vtable 0x9c)
    void show(const std::string& n, bool v) {
        Entry* e = find(n);
        if (e->type != 1 && e->type != 3) return;
        if (SeqNode* p = need(e, v ? "CTreeSequenceElements::show 0x100e31d0" : "CTreeSequenceElements::hide 0x100e3280"))
            p->setVisibility(v);
    }

    // addSequenceEvent 0x100028e7 -> CPlayable::addEvent 0x10007905: appended
    void addSequenceEvent(const std::string& n, const std::string& value, const std::string& ev) {
        Entry* e = find(n);
        // riu's 0x1009e160 reads the entry's +0x28 with no test
        if (!e && riu_ && strictMode()) strictCrash("CTreeSequenceElements::addSequenceEvent 0x1009e160 (no entry)");
        if (e && e->playable) e->playable->events.push_back({ev, value});
    }

    // setAnimoFN 0x10003972 -> CSpeakingAnimation::setAnimation 0x100012df
    void setAnimoFN(const std::string& n, const std::string& fn) {
        Entry* e = find(n);
        if (!e) return;
        if (auto* s = speaking(e, "CTreeSequenceElements::setAnimoFN 0x100e2e80")) s->setAnimation(fn);
    }

    // setWAVFN 0x100068fc: an entry of that name gives its playable (apply(CPlayable*)
    // 0x10002bad), else the scene's SOUND of that name, else the file (apply(CXString))
    void setWAVFN(const std::string& n, const std::string& w) {
        Entry* e = find(n);
        Entry* we = find(w);
        if (!e) return;
        auto* s = speaking(e, "CTreeSequenceElements::setWAVFN 0x100e2f40");
        if (!s) return;
        if (we) {
            auto* wav = dynamic_cast<SeqWav*>(we->playable);
            // anything else is used as a CSound4
            if (!wav && strictMode()) strictCrash("CSpeakingAnimation::apply 0x100e0ec0");
            s->apply(wav ? wav->player : nullptr);
            return;
        }
        // the current scene's object of that name: getSound 0x10004b01 whatever its type. riu's setWAVFN 0x1009e420
        // asks no scene object: an entry's playable, else apply(getWAVPath (CApplication vt 0x40) of the name)
        if (scene_ && !riu_)
            if (Object* o = scene_->getObject(w)) {
                auto* snd = dynamic_cast<Sound*>(o);
                if (!snd && strictMode()) strictCrash("CMC_Sound::getSound 0x1008aa90 (not a SOUND)");
                s->apply(snd ? snd->player() : nullptr);
                return;
            }
        // CApplication::getWAVPath 0x10003049 (vtable 0x3c) -> CWindow::GetSoundFXFullPath
        // 0x10004322: the wavs folder + "\" + the name
        s->apply(engine::resolveSoundFX(w));
    }

    // setStarting 0x10002fc7 (+0x9b) / setEnding 0x10005957 (+0x9c)
    void setStarting(const std::string& n, bool v, bool ending) {
        Entry* e = find(n);
        if (!e) return;
        if (auto* s = speaking(e, ending ? "CTreeSequenceElements::setEnding 0x100e3130"
                                         : "CTreeSequenceElements::setStarting 0x100e3090"))
            (ending ? s->ending : s->starting) = v;
    }

    // setPrefix 0x100041c4 -> CSpeakingAnimation::setPrefix 0x100042aa (+0xa8)
    void setPrefix(const std::string& n, const std::string& p) {
        Entry* e = find(n);
        if (!e) return;
        if (auto* s = speaking(e, "CTreeSequenceElements::setPrefix 0x100e29a0")) s->prefix = p;
    }

    // add(CXString, CXString) 0x1000137a: both found, parent->addChild(child) (vtable 0x18)
    void add(const std::string& n, const std::string& parent) {
        Entry* e = find(n);
        Entry* p = find(parent);
        if (!e || !p) return;
        if (!p->playable || !e->playable) {
            // a null parent is a null call, a group adds the null child and calls through it
            if (strictMode() && (!p->playable || p->playable->type() == 7)) strictCrash("CTreeSequenceElements::add 0x100e2b00");
            if (!p->playable || !e->playable) return;
        }
        p->playable->addChild(e->playable);
    }

    // setWaitMode 0x10001406: +0x38
    void setWaitMode(const std::string& n, bool v) {
        Entry* e = find(n);
        if (!e) return;
        if (SeqNode* p = need(e, "CTreeSequenceElements::setWaitMode 0x100e2a60")) p->waitMode = v;
    }

private:
    SeqNode* keep(std::unique_ptr<SeqNode> n) {
        SeqNode* r = n.get();
        out_.pool.push_back(std::move(n));
        return r;
    }

    // createSimple 0x10001ab4: an ANIMO of the current scene named by FILENAME plays EVENT;
    // else the file: an .ANN (shared through the resources, put on the screen at 1000) plays
    // EVENT, a .WAV is the CSound4 itself (CSound4(window, name, true, false)); any other
    // extension makes nothing. EVENT is resolveEventName, -1 falls back to its number
    void createSimple(Entry* e) {
        std::string ext;
        {
            std::string b = e->fileName;
            size_t s = b.find_last_of('\\');
            if (s != std::string::npos) b = b.substr(s + 1);
            Tokenizer t(b, ".");
            t.next();
            if (t.hasMore()) ext = t.next();
        }
        // risp's createSimple 0x1005bb00: getExtension lower cased against "ann" / "wav"
        if (engine::game().seqLoaderRisp) ext = script::upper(ext);
        auto eventOf = [&](Animo* a) {
            int ev = a->eventByName(e->event);
            return ev == -1 ? (int)script::toNumber(e->event) : ev;
        };
        UnitResources& ur = unitResources(eng_);
        // risp's createSimple 0x1005bb00 asks no scene object: the extension alone picks the .ann or .wav path
        const bool sceneLookup = !engine::game().seqLoaderRisp;
        if (sceneLookup && scene_ && riu_) {
            // riu's createSimple 0x1009cfa0: CMC_Animo::getAnimo of the scene's object by FILENAME whatever its type,
            // a null CAnimo6 goes on to the file; no addSeq (PIKLIB71 has no CMC_Animo list): the node keeps the
            // player it got (the port drops it when that object goes)
            if (Object* o = scene_->getObject(e->fileName)) {
                auto* a = dynamic_cast<Animo*>(o);
                if (!a && strictMode()) strictCrash("CMC_Animo::getAnimo 0x1009cfa0 (not an ANIMO)");
                if (a && a->hasPlayer()) {
                    Animo* p = a->player();
                    auto* ev = static_cast<SeqAnimoEvent*>(keep(std::make_unique<SeqAnimoEvent>(p, eventOf(p), a)));
                    // a player that is another object's (or the resources') lives on when this object goes, and
                    // the node keeps it, as the dll's; when that player goes first the node drops it (the dll's node
                    // keeps the freed CAnimo6; the port's dtor would read it)
                    a->addSeq(ev, nullptr, [ev, a]() {
                        if (ev->animo == a) ev->animo = nullptr;
                        ev->owner = nullptr;
                    });
                    if (p != a) p->addSeq(ev, nullptr, [ev]() { ev->animo = nullptr; });
                    e->playable = ev;
                    return;
                }
            }
        } else if (sceneLookup && scene_)
            if (auto* a = dynamic_cast<Animo*>(scene_->getObject(e->fileName))) {
                // the scene animo takes the playable into its list (addSeq 0x1000702c);
                // substAnimation 0x100075ef sets +0x8c to the new CAnimo, the same object here
                Animo* p = a->player();
                auto* ev = static_cast<SeqAnimoEvent*>(keep(std::make_unique<SeqAnimoEvent>(p, eventOf(p), a)));
                a->addSeq(ev, [ev, a]() { ev->animo = a->player(); }, [ev]() { ev->animo = ev->owner = nullptr; });
                e->playable = ev;
                return;
            }
        if (ext == "ANN") {
            // the unit's resources by the file name (get 0x10004f66), else a new CAnimo put on
            // the screen at 1000 and added to them
            auto a = std::static_pointer_cast<Animo>(ur.get(e->fileName, 'A'));
            if (!a) {
                a = std::make_shared<Animo>(scene_, nullptr);
                a->setName(e->fileName);
                a->loadFile(e->fileName, true);
                eng_.canvas().put(a.get(), 1000);
                ur.add(e->fileName, 'A', a);
            }
            out_.res->held.push_back(a);
            auto* ev = static_cast<SeqAnimoEvent*>(keep(std::make_unique<SeqAnimoEvent>(a.get(), eventOf(a.get()))));
            // riu: the resources' player of that file can be a scene ANIMO's own (its unload deletes it whatever the
            // tree holds): the node drops it then (the dll's node keeps the freed CAnimo6; the port's dtor would
            // read it)
            if (engine::game().seqOps) a->addSeq(ev, nullptr, [ev]() { ev->animo = nullptr; });
            e->playable = ev;
            return;
        }
        if (ext == "WAV") {
            // CResourcesManager::get 0x100def50 hands back the CSound4 made for the file before
            if (SeqWav* w = out_.res->wavs[e->fileName]) {
                e->playable = w;
                return;
            }
            // the unit's resources by getWAVPath 0x10003049 of the name, else a new
            // CSound4(window, that path, true, false) added to them
            std::string path = engine::resolveSoundFX(e->fileName);
            auto pl = std::static_pointer_cast<engine::SoundPlayer>(ur.get(path, 'S'));
            if (!pl) {
                pl = seqNewSound(eng_, path);
                ur.add(path, 'S', pl);
            }
            out_.res->held.push_back(pl);
            auto* w = static_cast<SeqWav*>(keep(std::make_unique<SeqWav>(pl.get())));
            out_.res->wavs[e->fileName] = w;
            e->playable = w;
        }
    }

    engine::Engine& eng_;
    Container* scene_;
    SeqTree& out_;
    std::function<void(SeqNode*, int)> obs_;
    std::vector<Entry> entries_;
    // PIKLIB71's CTreeSequenceElements (riu)
    bool riu_ = engine::game().seqOps != nullptr;
};

// risp's CMultimediaSequenceCreator::load 0x10044ec0 (PIKLib61): CFile::GetLine (fgets into a 0x400 buffer) until a
// line equals the one before it (at the end fgets leaves the buffer as it was; two blank lines in a row stop it too:
// krokodyl11.seq, glina.seq, piraci.seq and pap1..6seq.seq end early). '#' lines skipped. the first token lower cased
// ("name": the next token lower cased, added once); an entry of that name: the property token as it is, compared with
// lower case names, the value raw (setType lower cases it, setMode and true / false compare it as it is); ADD's parent
// lower cased, "root" without one; a number key converted and dropped
void loadSequenceRisp(Tree& tree, SeqFile& f) {
    std::string prev;
    while (true) {
        std::string line = f.eof() ? prev : f.getLine(0x3ff);
        if (line == prev) break;
        prev = line;
        if (!line.empty() && line[0] == '#') continue;
        Tokenizer tk(line, " =\n:");
        std::string cur = script::lower(tk.next());
        if (cur == "name") {
            std::string n = script::lower(tk.next());
            if (!tree.contains(n)) tree.add(n);
        }
        if (!tree.contains(cur)) continue;
        std::string t = tk.next();
        if (t == "type") {
            Entry* e = tree.find(cur);
            // setType 0x1005c1d0: the value lower cased against simple / sequence / speaking
            tree.setType(cur, script::upper(tk.next()));
            // create(find(name)) with no test of the entry (it is there: contains)
            if (!e) continue;
            tree.create(e);
            // no name is set (as riu's): the port keeps it for the trace tools only
            if (e->playable) e->playable->name = script::upper(cur);
        } else if (t == "filename") {
            if (Entry* e = tree.find(cur)) e->fileName = tk.next();
        } else if (t == "event") {
            if (Entry* e = tree.find(cur)) e->event = tk.next();
        } else if (t == "show") {
            tree.show(cur, true);
        } else if (t == "hide") {
            tree.show(cur, false);
        } else if (t == "mode") {
            // setMode 0x1005c600: exact sequence / random / parameter
            std::string m = tk.next();
            tree.setMode(cur, m == "sequence" ? "SEQUENCE" : m == "random" ? "RANDOM" : m == "parameter" ? "PARAMETER" : "");
        } else if (t == "seqevent") {
            std::string ev = tk.next();
            std::string value = tk.next();
            tree.addSequenceEvent(cur, value, ev);
        } else if (t == "animofn") {
            tree.setAnimoFN(cur, tk.next());
        } else if (t == "wavfn") {
            tree.setWAVFN(cur, tk.next());
        } else if (t == "starting" || t == "ending") {
            std::string v = tk.next();
            if (v == "true") tree.setStarting(cur, true, t == "ending");
            else if (v == "false") tree.setStarting(cur, false, t == "ending");
        } else if (t == "prefix") {
            tree.setPrefix(cur, tk.next());
        } else if (t == "add") {
            std::string parent = "root";
            if (tk.hasMore()) parent = script::lower(tk.next());
            tree.add(cur, parent);
        } else if (t == "sequence") {
            tk.next();
        } else if (t == "wait") {
            std::string v = tk.next();
            if (v == "true") tree.setWaitMode(cur, true);
            else if (v == "false") tree.setWaitMode(cur, false);
        }
    }
}

}  // namespace

// CFileNameResolver::resolve 0x100059b1: the last '\' part, its first '.' token
std::string seqPureFileName(const std::string& file) {
    std::string b = file;
    size_t s = b.find_last_of('\\');
    if (s != std::string::npos) b = b.substr(s + 1);
    return Tokenizer(b, ".").next();
}

SeqTree loadSequence(engine::Engine& eng, Container* scene, const std::string& text, const std::string& file,
                     std::function<void(SeqNode*, int)> observer) {
    SeqTree out;
    out.res = std::make_shared<SeqResources>();
    Tree tree(eng, scene, out, std::move(observer));
    SeqFile f(text);
    if (engine::game().seqLoaderRisp) {
        loadSequenceRisp(tree, f);
        if (Entry* e = tree.find(script::lower(seqPureFileName(file)))) out.root = e->playable;
        return out;
    }
    do {
        std::string line = f.getLine();
        if (!line.empty() && line[0] == '#') continue;
        Tokenizer tk(line, " =\n:");
        std::string t = tk.next();
        if (t == "NAME") {
            std::string n = tk.next();
            // a repeated name keeps its one entry (contains 0x10007b3a), and the entry's next TYPE
            // overwrites +0x34 (create 0x10005204): the old playable stays in its group, undeleted.
            // PRZEGRANA_9_0 in rtype/narrator.seq plays twice this way, with two wavs
            if (!tree.contains(n)) tree.add(n);
        }
        if (!tree.contains(t)) continue;
        std::string cur = t;
        t = tk.next();
        if (t == "TYPE") {
            Entry* e = tree.find(cur);
            if (!e) continue;
            tree.setType(cur, tk.next());
            tree.create(e);
            // setName on the entry's playable, which an unknown type never made. riu's load 0x10082470 sets no name at
            // all (setType, then create(find(name)) 0x1009d670): the port keeps it for the trace tools only, nothing
            // of riu's reads it
            if (!e->playable) {
                if (strictMode() && !engine::game().seqOps) strictCrash("CPlayable::setName 0x100dd7b0 (no playable)");
                continue;
            }
            e->playable->name = cur;
        } else if (t == "FILENAME") {
            if (Entry* e = tree.find(cur)) e->fileName = tk.next();
        } else if (t == "EVENT") {
            if (Entry* e = tree.find(cur)) e->event = tk.next();
        } else if (t == "SHOW") {
            tree.show(cur, true);
        } else if (t == "HIDE") {
            tree.show(cur, false);
        } else if (t == "MODE") {
            tree.setMode(cur, tk.next());
        } else if (t == "SEQEVENT") {
            std::string ev = tk.next();
            std::string value = tk.next();
            tree.addSequenceEvent(cur, value, ev);
        } else if (t == "ANIMOFN") {
            tree.setAnimoFN(cur, tk.next());
        } else if (t == "WAVFN") {
            tree.setWAVFN(cur, tk.next());
        } else if (t == "STARTING" || t == "ENDING") {
            std::string v = tk.next();
            if (v == "TRUE") tree.setStarting(cur, true, t == "ENDING");
            else if (v == "FALSE") tree.setStarting(cur, false, t == "ENDING");
        } else if (t == "PREFIX") {
            tree.setPrefix(cur, tk.next());
        } else if (t == "ADD") {
            std::string parent = "ROOT";
            if (tk.hasMore()) parent = tk.next();
            tree.add(cur, parent);
        } else if (t == "SEQUENCE") {
            tk.next();  // setSequence 0x1000503d does nothing
        } else if (t == "WAIT") {
            std::string v = tk.next();
            if (v == "TRUE") tree.setWaitMode(cur, true);
            else if (v == "FALSE") tree.setWaitMode(cur, false);
        }
        // a number key is converted and dropped
    } while (!f.eof());
    if (Entry* e = tree.find(seqPureFileName(file))) out.root = e->playable;
    return out;
}

// ---- CMC_Sequence ------------------------------------------------------------------

void Sequence::archive(XArchive& ar) {
    serializeBase(ar);
    if (ar.storing) ar.putString(file_);
    else ar.getString(file_);
}

Sequence::Sequence(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TSequence) {
    if (!e) return;
    file_ = e->get("FILENAME");
    initHandlers(c, e);
    // risp's CMC_Sequence ctor 0x1003ba90 loads the tree (sequence_risp.cpp)
    if (engine::game().seqLoaderRisp) loadRisp();
}

Sequence::~Sequence() = default;

// CMC_Sequence::done 0x10004e44 (rikwa 0x10004f16), with true: the tree goes here, so at an unload
// a speaking node leaves before any SOUND or ANIMO of the scene has been told done or deleted
void Sequence::doneOnUnload() {
    // riu's CMC_Sequence has CMC_Object::done 0x1005e5c0 (vt 0x24) and no doneFirst: the tree stays until the object goes
    if (!engine::game().seqOps) tree_ = SeqTree{};
    Object::done();
}

bool Sequence::doneFirst() const { return engine::game().seqOps == nullptr; }

std::vector<std::string> Sequence::signalNames() const {
    return {"ONINIT", "ONDONE", "ONSIGNAL", "ONSTARTED", "ONFINISHED"};
}

// CMC_Sequence::init 0x10005b41 (body 0x10089580): the tree loaded on every call, then
// CMC_Object::init 0x10004ba1 (ONINIT)
void Sequence::init() {
    if (auto* r = engine::game().seqOps) return (this->*r->seqInit)();
    loadTree();
    Object::init();
}

MultimediaSequenceCreator::MultimediaSequenceCreator(engine::Engine& eng, Container* scene, const std::string& name,
                                                     bool f)
    : flag(f) {
    // riwc 0x100c8340 (listing 0x100c8363..0x100c83a2): the CXObject bytes and +0x10 are written, the flag
    // argument is not: +0x14 keeps what the heap held, which ~CMultimediaSequenceCreator 0x100c83d0 reads to
    // decide the tree's delete. read as 0 here. unreachable in riwc: no reference but the export table
    if (engine::game().seqCreatorFlagUnset) flag = false;
    if (name.empty() || !scene) return;
    auto data = platform::vfs().read(engine::resolveFile(name, scene->fileDir()));
    if (!data) return;
    tree = loadSequence(eng, scene, *data, name);
}

// CMultimediaSequenceCreator::load 0x100031ca, with this as every node's observer. +0x50 takes
// what it gives, an older tree is left as it is
void Sequence::loadTree() {
    if (file_.empty() || !container_) return;
    engine::Engine* en = container_->engine();
    if (!en) return;
    if (loaded_) leaked_.push_back(std::move(tree_));
    tree_ = SeqTree{};
    loaded_ = false;
    auto data = platform::vfs().read(engine::resolveFile(file_, container_->fileDir()));
    if (!data) return;
    loaded_ = true;
    tree_ = loadSequence(*en, container_, *data, file_, [this](SeqNode* p, int code) { onPlayable(p, code); });
    if (tree_.root)
        tree_.root->each([this](SeqNode* n) { n->finishSignalled = [this] { return signalFlag("ONFINISHED"); }; });
}

// getSequence 0x1000119f (body 0x100891e0): +0x50 null and a FILENAME call init through the
// vtable (0x28), so the tree loads there and ONINIT comes again
SeqNode* Sequence::root() {
    // riu's getSequence 0x10069c40: +0x40 as it is
    if (engine::game().seqOps) return tree_.root;
    if (!loaded_ && !file_.empty()) init();
    return tree_.root;
}

// CMC_Sequence::onPlayableStarted 0x10001e92: a node without parent sends ONSTARTED, any
// other ONSTARTED^NAME; onPlayableFinished 0x10006fff: the root ONFINISHED, any other node
// ONFINISHED^NAME. every node reports here after its parent, so a child's finish that ends
// the root reads ONFINISHED, ONFINISHED^CHILD
// both only while the +0x34 flag is set ([3] ONSTARTED, [4] ONFINISHED)
void Sequence::onPlayable(SeqNode* n, int code) {
    if (code == 1 && !signalFlag("ONSTARTED")) return;
    if (code == 3 && !signalFlag("ONFINISHED")) return;
    if (code == 1) {
        if (!n->parent) onSignal("ONSTARTED");
        else onSignal("ONSTARTED^" + script::upper(n->name));
    } else if (code == 3) {
        if (n == tree_.root) onSignal("ONFINISHED");
        else onSignal("ONFINISHED^" + script::upper(n->name));
    }
}

// volume / pan curves of setVolume 0x10001bef / setPanning 0x10002d65, as on SOUND
int seqVolumeCb(int v) {
    int cb = ((v - 800) * 3200) / 800;
    return cb < -3099 ? -10000 : cb;
}

int seqPanCb(int v) {
    // ric's setPanning 0x1009ce80 / run 0x1009cb60 case 9 (0x1009ccdd): (v - 400) * 3200 (lea, lea, shl: 32 bits)
    // over 400 at once (the 0x51eb851f multiply, sar 7, the sign bit added), the same clamps
    if (const int div = engine::game().seqPanDivisor) {
        const int cb = (int32_t)((uint32_t)(v - 400) * 3200u) / div;
        return cb < -3099 ? -10000 : cb > 3099 ? 10000 : cb;
    }
    int cb = (((v - 400) * 3200) / 800) / 2;
    return cb < -3099 ? -10000 : cb > 3099 ? 10000 : cb;
}

// CMC_Runner::getParameter 0x1000605f indexes the argument vector unchecked
static void needArgs(const script::Args& a, size_t n, const char* fn) {
    if (a.size() < n && strictMode()) strictCrash(fn);
}

// CMC_Sequence_Runner::run 0x1008a460
Value Sequence::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (auto* r = engine::game().seqOps) return (this->*r->seqCall)(ctx, m, a);
    static const char* const kMethods[] = {"PLAY", "STOP", "PAUSE", "RESUME", "SHOW", "HIDE", "ISPLAYING",
                                           "SETVOLUME", "SETPAN", "SETFREQ", "GETEVENTNAME", "GETPLAYING"};
    SeqNode* r = root();
    if (!r) {
        // getSequence 0x1000119f gives null without a loaded file; a .seq without a root entry
        // leaves the loader's CFileNameResolver there, freed (deleted at 0x100dcfc8, returned at
        // 0x100dcfdc). every case calls through it
        for (const char* k : kMethods)
            if (m == k && strictMode()) strictCrash("CMC_Sequence_Runner::run 0x1008a460 (no sequence, or a freed resolver as the root)");
        return Object::call(ctx, m, a);
    }
    if (m == "PLAY") {
        // play 0x100051af: one argument plays the event; otherwise argument 1 names an ARRAY
        // whose items fill the 'x' / 'X' of the event's parameter (getParameter 0x100041ce),
        // or, when no such object exists, is the parameter itself; the result is written
        // back into the event (setParameter 0x100051b4) and the event played
        if (a.size() == 1) {
            r->playEvent(a[0].toStr());
            return {};
        }
        needArgs(a, 2, "CMC_Sequence_Runner::play 0x10089660 (missing argument)");
        if (a.size() < 2) return {};
        std::string ev = a[0].toStr();
        Object* v = ctx.cont ? ctx.cont->getObject(a[1].toStr()) : nullptr;
        std::string par;
        if (!v) {
            par = a[1].toStr();
        } else {
            par = r->lookupEvent(ev);
            auto* arr = dynamic_cast<Array*>(v);
            // a non ARRAY answers vtable 0xd8 / 0xa0 with other methods
            if (!arr && strictMode()) strictCrash("CMC_Sequence_Runner::play 0x10089660 (not an ARRAY)");
            // the loop runs to the array size and indexes the string with it; past the
            // string's end the dll reads heap bytes, here it stops there
            int size = arr ? (int)arr->items.size() : 0;
            int k = 0;
            for (int i = 0; i < size && i < (int)par.size(); i++) {
                if (par[i] != 'x' && par[i] != 'X') continue;
                int n = seqArrayItemRaw(arr->items[k++]);
                par[i] = (char)(n < 9 ? n + '1' : n < 0x22 ? n + '8' : n + '?');
            }
        }
        r->setEventParameter(ev, par);
        r->playEvent(ev);
        return {};
    }
    if (m == "STOP") {
        // stop 0x10005c22: bool argument, TRUE without one, only while playing
        bool n = a.empty() ? true : a[0].toBool();
        if (r->isPlaying()) r->stop(n);
        return {};
    }
    if (m == "PAUSE") return r->pause(), Value{};
    if (m == "RESUME") return r->resume(), Value{};
    if (m == "ISPLAYING") return Value::ofBool(r->isPlaying());
    if (m == "GETEVENTNAME") {
        // getEventName 0x100053e4: no argument is the last event (+0x5c), a name asks
        // getLastPlayedEvent 0x10007b08
        if (a.empty()) return Value::ofStr(r->lastEvent);
        auto* g = dynamic_cast<SeqGroup*>(r);
        // CSequencedPlayable::getLastPlayedEvent is called on the root whatever it is (0x10089c61)
        if (!g && strictMode()) strictCrash("CMC_Sequence_Runner::getEventName 0x10089c30 (root not a sequence)");
        return Value::ofStr(g ? g->lastPlayedEvent(a[0].toStr()) : r->lastEvent);
    }
    if (m == "GETPLAYING") {
        // getPlaying 0x10003afd: the name of the playing leaf, "" when none
        SeqNode* p = r->getPlaying();
        return Value::ofStr(p ? p->name : "");
    }
    if (m == "SHOW") return r->setVisibility(true), Value{};
    if (m == "HIDE") return r->setVisibility(false), Value{};
    if (m == "SETVOLUME" || m == "SETPAN" || m == "SETFREQ") {
        // CPlayable::setVolume / setPanning / setFrequency 0x10005911 0x10004f61 0x10001fff
        // only store on the root; a group hands them to the child it starts
        needArgs(a, 1, "CMC_Sequence_Runner::setVolume 0x10089ab0 (missing argument)");
        int v = a.empty() ? 0 : a[0].toInt();
        if (m == "SETVOLUME") r->setVolume(seqVolumeCb(v));
        else if (m == "SETPAN") r->setPanning(seqPanCb(v));
        else r->setFrequency(v);
        return {};
    }
    return Object::call(ctx, m, a);
}

}
