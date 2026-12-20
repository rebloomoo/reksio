#include "objects/animo.h"
#include "engine/rvecstatics.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

#include "engine/engine.h"
#include "objects/archive.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "engine/random.h"
#include "objects/behaviour.h"
#include "objects/canvasobserver.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "objects/freedgfx.h"
#include "objects/image.h"
#include "objects/sequence.h"
#include "objects/variable.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/interp.h"
#include "script/xstring.h"

namespace bloomoo::objects {

using script::upper;

static std::string signalEvent(const std::string& upperName);

// CMC_Animo::CMC_Animo(container, element) 0x10004d36
Animo::Animo(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "", TAnimo) {
    if (!e) return;
    std::string file = e->get("FILENAME");
    toCanvas = e->getBool("TOCANVAS");
    bool vis = e->getBool("VISIBLE");
    bool flush = e->getBool("FLUSHAFTERPLAYED");
    // a missing or empty PRELOAD means preload (0x1002f8f0: the value empty or TRUE)
    bool preload = !e->has("PRELOAD") || e->get("PRELOAD").empty() || e->getBool("PRELOAD");
    preloadProp = preload;
    monitorCollisionProp = e->getBool("MONITORCOLLISION");
    monitorCollisionAlphaProp = e->getBool("MONITORCOLLISIONALPHA");
    priority = e->getInt("PRIORITY");
    int f = e->getInt("FPS");
    if (f == 0) f = 15;
    // the CAnimo6 gets the CMC_Animo observer only after load, the visibility and the canvas
    // (CPlayable::addNotifier at 0x1002fb91): the first frame set by Load / show raises nothing
    load(file, preload);
    Animo* p = player_;
    // FLUSHAFTERPLAYED goes on this first player only (vtable 0x10 after load): a later LOAD's
    // player does not have it
    p->flushAfterPlayed = flush;
    if (monitorCollisionProp || monitorCollisionAlphaProp) sceneMonitorCollisions(monitorCollisionAlphaProp);
    // put 0x10004151 does nothing to a listed player already on the screen
    if (toCanvas)
        if (auto* en = eng()) en->canvas().put(p, priority);
    // CAnimo::setVisibility 0x10003b93
    if (vis) p->show();
    else p->hide();
    // riu's ctor 0x1002bfe0 reads no FPS: the file's stays
    if (!engine::game().animoNoFpsProperty) p->fps = f < 1 ? 1 : f;
    p->addCmcObserver(this);
    // risp 0x100256e0 reads neither
    if (!engine::game().animoNoButtonProps) {
        asButton = e->getBool("ASBUTTON");
        onFirstFrame = e->getBool("ONFIRSTFRAME");
    }
    initHandlers(c, e);
    verifyHandlers();
}

void Animo::archive(XArchive& ar) {
    serializeBase(ar);
    auto* en = eng();
    if (ar.storing) {
        if (!hasPlayer_) {
            // getFileName of a null +0x58
            if (strictMode()) strictCrash("CMC_Animo::serialize 0x1002f520 (no CAnimo6)");
            return;
        }
        Animo* p = player_;
        int prio = en ? en->canvas().priority(p) : -1;
        ar.putBool(asButton);
        ar.putBool(monitorCollisionProp);
        ar.putBool(monitorCollisionAlphaProp);
        ar.putString(p->fileName());
        ar.putBool(prio == -1);
        ar.putBool(p->visible);
        ar.putInt(priority);
        ar.putBool(p->flushAfterPlayed);
        ar.putBool(preloadProp);
        return;
    }
    uint8_t button = asButton, mon = monitorCollisionProp, monAlpha = monitorCollisionAlphaProp;
    uint8_t offScreen = 0, vis = 0, rel = 0, pre = preloadProp;
    std::string name;
    int32_t prio = priority;
    ar.getBool(button);
    ar.getBool(mon);
    ar.getBool(monAlpha);
    ar.getString(name);
    ar.getBool(offScreen);
    ar.getBool(vis);
    ar.getInt(prio);
    ar.getBool(rel);
    ar.getBool(pre);
    asButton = button;
    monitorCollisionProp = mon;
    monitorCollisionAlphaProp = monAlpha;
    priority = prio;
    preloadProp = pre;
    load(name, preloadProp);
    Animo* p = player_;
    p->flushAfterPlayed = rel;
    if (vis) p->show();
    else p->hide();
    if (monitorCollisionProp || monitorCollisionAlphaProp) sceneMonitorCollisions(monitorCollisionAlphaProp);
    if (offScreen == 1 && en) en->canvas().put(p, priority);
}

void Animo::addCmcObserver(Animo* cmc) {
    // CPlayable::addNotifier 0x100053f8: no duplicates
    if (std::find(cmcObs_.begin(), cmcObs_.end(), cmc) != cmcObs_.end()) return;
    cmcObs_.push_back(cmc);
    cmc->observed_.push_back(this);
}

// CPlayable::setNotifier 0x10004cbe: removeAll on the notifier list (CXArray vtable 0x54), then the
// observer added when find (0x48) does not have it
void Animo::setCmcNotifier(Animo* cmc) {
    for (auto& o : observers_) o.first = nullptr;
    for (Animo* c : std::vector<Animo*>(cmcObs_)) removeCmcObserver(c);
    addCmcObserver(cmc);
}

void Animo::setNotifier(const void* key, std::function<void(int)> fn) {
    for (auto& o : observers_) o.first = nullptr;
    for (Animo* c : std::vector<Animo*>(cmcObs_)) removeCmcObserver(c);
    addObserver(key, std::move(fn));
}

void Animo::removeCmcObserver(Animo* cmc) {
    cmcObs_.erase(std::remove(cmcObs_.begin(), cmcObs_.end(), cmc), cmcObs_.end());
    cmc->observed_.erase(std::remove(cmc->observed_.begin(), cmc->observed_.end(), this), cmc->observed_.end());
}

Animo::~Animo() {
    flushRefs();
    dropMergeState(this);
    // the dll leaves a DRAWONTO queue entry dangling; here it goes with the animo
    if (container_)
        for (auto& n : drawnOnto_)
            if (auto* img = dynamic_cast<Image*>(container_->getObject(n))) img->dropQueued(this);
    if (hasPlayer_ && player_ != this) leavePlayer(eng() && unitResources(*eng()).contains(player_));
    // other ANIMOs still holding this object's own player (only when it is deleted on its own,
    // a scene unload runs every done first): the dll's CAnimo6 lives on, here they lose it
    for (Animo* h : std::vector<Animo*>(holders_)) {
        h->player_ = h;
        h->playerRef_.reset();
        h->hasPlayer_ = false;
    }
    holders_.clear();
    // a CMC_Animo freed while still a notifier of a player that lives on: the dll's next
    // notify calls freed memory, here it is taken off
    for (Animo* p : std::vector<Animo*>(observed_)) p->removeCmcObserver(this);
    for (Animo* c : std::vector<Animo*>(cmcObs_)) removeCmcObserver(c);
    if (unitRef_)
        if (auto* en = eng()) unitResources(*en).forget(this);
    auto seqs = seqs_;
    seqs_.clear();
    for (auto& s : seqs)
        if (s.gone && !s.freed) s.gone();
    detach();
}

void Animo::detach() {
    dropRandom();
    dropFrameObjects();
    if (auto* en = eng()) {
        if (listening) en->input().removeMouseListener(this);
        // ~CMC_Animo N 0x1002dba0 / W 0x1002def0 / riwc 0x100390b0 never calls removeNotifier: a
        // CMC_Animo still listed (its done skipped vt 0xa4) stays in +0x14 as freed memory
        en->collisions().observerFreed(this);
        en->forgetDrawable(this);
        en->anims().remove(this);
    }
}

engine::Engine* Animo::eng() const { return container_ ? container_->engine() : nullptr; }

std::vector<std::string> Animo::signalNames() const {
    // risp's 0x10025c00: new(0x2c), the first ten names below and a null (no ONFOCUSON / ONFOCUSOFF / ONCLICK /
    // ONRELEASE: risp's CMC_Animo is no mouse listener)
    if (engine::game().animoBehavioursRisp)
        return {"ONINIT",   "ONDONE",    "ONSIGNAL",       "ONSTARTED",   "ONFINISHED",
                "ONPAUSED", "ONRESUMED", "ONFRAMECHANGED", "ONCOLLISION", "ONCOLLISIONFINISHED"};
    // CMC_Animo::getBehavioursList 0x10007220, in the dll's order (the flag indices of +0x34)
    return {"ONINIT",      "ONDONE",      "ONSIGNAL",       "ONSTARTED",   "ONFINISHED",
            "ONPAUSED",    "ONRESUMED",   "ONFRAMECHANGED", "ONCOLLISION", "ONCOLLISIONFINISHED",
            "ONFOCUSON",   "ONFOCUSOFF",  "ONCLICK",        "ONRELEASE"};
}

// CMC_Animo::clone 0x10001771 + CAnimo copy ctor 0x10005614 (N 0x100ae870, W 0x100af060) and
// CGraphicsObject(CWindow, CGraphicsObject&) 0x100055ab: same file, state copied, stopped, on
// the canvas at the original's priority (0 when it was not there). the flags (+0x224), the
// direction (+0x23c) and the anchor stay 0; +0x140 is never written (the heap's, false here)
std::unique_ptr<Object> Animo::cloneObject() {
    // the copy is of +0x58
    const Animo& s = *player_;
    auto c = std::make_unique<Animo>(container_, nullptr);
    c->setName(name_);
    c->type_ = type_;
    c->file_ = s.file_;
    c->hasPlayer_ = true;
    c->selfLive_ = true;
    c->data_ = s.data_;
    // the copy points at the same frames
    c->own_ = s.own_;
    // the event records are copied, each with its loop counter (+0x2c)
    c->evs_ = s.evs_;
    c->loopCounters_ = s.loopCounters_;
    c->gx_ = s.gx_;
    c->gy_ = s.gy_;
    c->px_ = s.px_;
    c->py_ = s.py_;
    c->clip = s.clip;
    c->fps = s.fps;
    // 0x100ae870 copies +0x1f0 / +0x200; +0x248 is 0
    c->author_ = s.author_;
    c->description_ = s.description_;
    c->ev = s.ev;
    c->image = s.image;
    // riu's CAnimo copy 0x100048e0: CGraphicsObject's copy 0x10002d30 takes +0x9c, +0x8c and +0xb4 as they are
    c->rleViewDecoded_ = s.rleViewDecoded_;
    c->frame = s.frame;
    c->visible = s.visible;
    c->opacity = s.opacity;
    if (auto* en = eng()) {
        int p = en->canvas().priority(player_);
        en->canvas().put(c.get(), p == -1 ? 0 : p);
        en->anims().add(c.get());
    }
    c->setEventFrame(c->ev, c->frame);
    // the clone's CMC_Animo (0x1002daa0) is set as its notifier last (setNotifier, vtable 0x2c)
    c->setCmcNotifier(c.get());
    return c;
}

// CMC_Animo::load 0x1002f070 / CAnimo::Load 0x100020bd: a player of the same file stays as it
// is (equalsIgnoreCase on its file name), any other file gets a fresh player; the canvas slot
// and priority survive. either way the +0x68 loop runs (0x1002f3d0)
void Animo::load(const std::string& file, bool preload) {
    if (!(hasPlayer_ && script::equalsIgnoreCase(player_->file_, file))) loadPlayer(file, preload);
    // 0x1002f3d0: every playable of +0x68 gets the player (substAnimation), the same one too
    auto seqs = seqs_;
    for (auto& s : seqs) {
        if (s.freed) strictCrash("CMC_Animo::load 0x1002f070 (substAnimation on a freed node)");
        if (s.subst) s.subst();
    }
}

// CMC_Animo::load N 0x1002f070 / W 0x1002f3c0 past the compare. in a scene (container type 0x3ea)
// with a file name the unit's CResourcesManager (getDefUnit, +0x80) holds the players by file
// name: the old one only loses a reference (remove 0x10005d2b, W 0x10005df3: hidden, off the
// screen and deleted at 0), the new one is the listed player of that name with one more (get
// 0x10004f66) or a new CAnimo6 added to it (add 0x10003d5a). so the scene's ANIMOs of one file
// share one CAnimo6 (CUTSCENKI's _PUSTA.ANN placeholders until each LOADs its own), and a
// sequence's speaking node with that ANIMOFN finds it too (CSpeakingAnimation::setAnimation
// 0x100012df). anywhere else, and in a scene for an empty name, the old player is hidden, off the
// screen and deleted, and a new one made (in a scene still added to the list)
void Animo::loadPlayer(const std::string& file, bool preload) {
    auto* en = eng();
    Animo* old = hasPlayer_ ? player_ : nullptr;
    // GetPriority of +0x58, -1 off the screen
    int prio = en && old ? en->canvas().priority(old) : -1;
    UnitResources* ur = en && container_ && container_->type() == TScene ? &unitResources(*en) : nullptr;
    Animo* p;
    if (!ur || file.empty()) {
        if (old) {
            // vtable 0xa4 removeCollisionsMonitoring, the player's Visible(0), >>, delete
            removeCollisionsMonitoring();
            if (ur && ur->uses(old) > 1) {
                // a listed player the others still hold: they keep a freed one in the dll
                if (strictMode()) strictCrash("CMC_Animo::load 0x1002f070 (a listed player deleted under its holders)");
                leavePlayer(true);
            } else {
                if (ur) ur->remove(old);
                touchFreedGfx(old, "CMC_Animo::load 0x1002f070 (Visible of the old CAnimo, ~CButton 0x100a3130 deleted it)");
                old->setVisible(false);
                leavePlayer(false);
            }
        }
        p = freshPlayer();
        p->initPlayer(file, preload);
        if (ur) ur->add(file, 'A', p == this ? selfRef() : playerRef_);
    } else {
        if (old) {
            removeCollisionsMonitoring();
            leavePlayer(true);
        }
        auto listed = std::static_pointer_cast<Animo>(ur->get(file, 'A'));
        if (listed) {
            p = listed.get();
            if (p != this) playerRef_ = listed;
        } else {
            p = freshPlayer();
            p->initPlayer(file, preload);
            ur->add(file, 'A', p == this ? selfRef() : playerRef_);
        }
    }
    player_ = p;
    hasPlayer_ = true;
    if (p != this) p->holders_.push_back(this);
    if (prio > -1 && en) {
        // put 0x10004151 does nothing to a listed player already on the screen
        en->canvas().put(p, prio);
        // the CMC_Animo observer goes on the new player here, after put (0x1002f377): vtable 0x2c
        // of the player's CPlayable is setNotifier, so a listed player loses every other notifier
        p->setCmcNotifier(this);
        if (monitorCollisionProp || monitorCollisionAlphaProp) sceneMonitorCollisions(monitorCollisionAlphaProp);
        // setMonitorCollisions(+0x65 || +0x66)
        p->monitorCollisions = monitorCollisionProp || monitorCollisionAlphaProp;
    }
}

std::shared_ptr<Animo> Animo::selfRef() {
    if (!unitRef_) unitRef_ = std::shared_ptr<Animo>(this, [](Animo*) {});
    return unitRef_;
}

// this object's own player when no ANIMO holds it any more, else a CAnimo6 of its own making
Animo* Animo::freshPlayer() {
    playerRef_.reset();
    if (!selfLive_ && holders_.empty()) return this;
    auto np = std::make_shared<Animo>(container_, nullptr);
    np->setName(name_);
    playerRef_ = np;
    return np.get();
}

// new CAnimo6(window) (the CAnimationManager add in the ctor), setFileName, Load when preload
void Animo::initPlayer(const std::string& file, bool preload) {
    auto* en = eng();
    selfLive_ = true;
    hasPlayer_ = true;
    player_ = this;
    // a new CAnimo6 does not release after use (FLUSHAFTERPLAYED is the ctor's, on its first player)
    flushAfterPlayed = false;
    // and has no notifiers: a CMC_Animo observer comes from its caller (CMC_Animo::load sets it
    // only in the canvas branch, after Load), so its first SetEventFrame tick reaches no script
    for (auto& o : observers_) o.first = nullptr;
    for (Animo* c : std::vector<Animo*>(cmcObs_)) removeCmcObserver(c);
    slot_ = nullptr;
    dropRandom();
    file_ = file;
    data_.reset();
    own_ = std::make_shared<Own>();
    evs_ = {};
    stream_.reset();
    loopCounters_.clear();
    ev = frame = 0;
    image = -1;
    state = 1;
    pstatus = 0;
    drawnImage_ = -1;
    setData44Frame(-1);  // a new CAnimo6: +0x44 0
    reverse = 0;
    fps = 15;
    flags = 0;
    author_ = "Piotr Krasuski";
    description_.clear();
    randomFrames_ = 0;
    loadAtStart_ = -1;
    gx_ = gy_ = 0;
    px_ = py_ = 0;
    w_ = h_ = 0;
    anchorX = anchorY = 0;
    clip = {};
    monitorCollisions = false;
    // a new CGraphicsObject starts visible
    visible = true;
    opacity = 0xff;
    if (en) en->anims().add(this);
    if (preload && !file.empty() && en) {
        std::string path = engine::resolveFile(file, container_ ? container_->fileDir() : "");
        loadAnnFile(en->resources().ann(path, packState()));
    }
}

// CAnimo::Load(CXString) N 0x100aede0 / W 0x100af5d0 (vtable 0xb4, the same in both): a stack
// CFile, Open; opened: vtable 0xb8 Load(CFile*), Close, vtable 0x7c Visible(1) (CGraphicsObject 0x10006f82:
// +0x154 and the invalidate), then with +8 clear getFirstEvent and SetEventFrame(first, 0), and
// ~CFile 0x100018b6 last. Close N 0x100f51d0 / W 0x100f5250 fflushes and fcloses +0x10 but leaves
// it, so ~CFile runs fflush and fclose on the same FILE again. msvcr80 (sha256 120cd25f..., both
// games): fclose 0x78141fde -> _fclose_nolock 0x78141f6b closed it to _flag 0; the FILE itself is
// never freed (__getstream 0x7817ab30 keeps every slot of __piob, the first 20 in _iob). the
// second fflush 0x7813e7f1 locks it (the lock lives), __flush 0x7813e673 writes nothing (_flag & 3
// is 0), sets _cnt 0 and _ptr to _base, and returns 0; the second fclose finds _flag & 0x83 clear,
// sets _flag 0 and returns EOF; ~CFile ignores both. nothing changes, unless an fopen took the
// freed slot in between (__getstream hands out the lowest slot with _flag & 0x83 clear): then
// ~CFile flushes and closes that other file. between Close and ~CFile only PlaySoundFX opens one
// (a 0x400000 frame's CSndStream, whose CStreamedWAV holds its file in a CFile), and only while
// playing (+0x238 0). of the other threads (the six CreateThread sites and the winmm timer) the
// sound timer 0x100ecb60 only reads, seeks and tells through CStreamedWAV's CFile, and the movie,
// net and internet ones belong to elements neither game has
void Animo::loadAnnFile(std::shared_ptr<engine::AnnData> d) {
    lastSecondClose_ = 0;
    if (!d) {
        // Open failed: the " - Failed." log line, no Load(CFile*) and no Visible(1), then the
        // same tail (+8 is 0: only Load(CFile*) writes it)
        loadTail();
        // risp's CAnimo::Load(CXString) 0x10005e30 sends a load error to CWindow::QuitOnError (game.h)
        if (auto f = engine::game().animoLoadError) f(*this);
        return;
    }
    const int opens = streamOpens_;
    attach(std::move(d));
    if (streamOpens_ != opens) {
        // the new stream took the slot when no lower one was free (PlaySoundFX deleted the old
        // CSndStream first, which frees its own slot): ~CFile then closes the new stream's file
        // under it. no load of either game plays (a fresh CAnimo6 has +0x238 1, Flush sets 1,
        // Play needs an event with frames); guarded: the stream plays on
        lastSecondClose_ = 1;
        if (strictMode()) strictCrash("CAnimo::Load 0x100aede0 (~CFile closes the stream file opened in the freed slot)");
    }
}

void Animo::loadFile(const std::string& file, bool preload) { initPlayer(file, preload); }

// the player deleted: its inspector entry, sounds, notifiers and PLAYRAND entries go with it,
// it leaves the screen and the animation manager
void Animo::dieAsPlayer() {
    if (!selfLive_) return;
    selfLive_ = false;
    auto* en = eng();
    if (en) en->collisions().forget(this);
    if (stream_) stream_->stop(false);
    if (slot_) slot_->stop(false);
    slot_ = nullptr;
    for (auto& o : observers_) o.first = nullptr;
    for (Animo* c : std::vector<Animo*>(cmcObs_)) removeCmcObserver(c);
    dropRandom();
    if (en) {
        en->canvas().remove(this);
        en->anims().remove(this);
    }
}

// +0x58 let go of: through the unit's list (remove: at 0 vtable 0x28, which is
// CPlayable::getNotifiers 0x10007acc with its result unused, then hide, >> and delete), or deleted
// outright
void Animo::leavePlayer(bool listed) {
    Animo* p = player_;
    auto* en = eng();
    UnitResources* ur = en ? &unitResources(*en) : nullptr;
    if (listed && ur && ur->contains(p)) {
        if (ur->remove(p)) {
            p->hide();
            p->dieAsPlayer();
        }
    } else {
        p->dieAsPlayer();
    }
    if (p != this) p->holders_.erase(std::remove(p->holders_.begin(), p->holders_.end(), this), p->holders_.end());
    player_ = this;
    playerRef_.reset();
    hasPlayer_ = false;
}

void Animo::releasePlayer() {
    Animo* p = player_;
    if (p != this) {
        if (playerRef_) leaked_.push_back(playerRef_);
        p->holders_.erase(std::remove(p->holders_.begin(), p->holders_.end(), this), p->holders_.end());
    }
    player_ = this;
    playerRef_.reset();
    hasPlayer_ = false;
}

// CMC_Animo::addSeq 0x1000702c: the list made on first use, a playable added once
void Animo::addSeq(const void* key, std::function<void()> subst, std::function<void()> gone) {
    for (auto& s : seqs_)
        if (s.key == key) return;
    seqs_.push_back({key, std::move(subst), std::move(gone)});
}

void Animo::seqFreed(const void* key) {
    for (auto it = seqs_.begin(); it != seqs_.end(); ++it)
        if (it->key == key) {
            if (it->subst) it->freed = true;
            else seqs_.erase(it);
            return;
        }
}

// the entries go here, as substAnimation(0) leaves the node no way back to this list; the player
// goes with them (the resources' remove, or its delete), before ONDONE
void Animo::done() {
    // riu 0x1002e530 (objects/animo_riu_risp.cpp)
    if (auto own = engine::game().animoDone) return own(*this);
    if (hasPlayer_) {
        auto seqs = seqs_;
        for (auto& s : seqs) {
            if (s.freed) strictCrash("CMC_Animo::done 0x1002edb0 (substAnimation on a freed node)");
            if (s.subst && s.gone) s.gone();
        }
        seqs_.erase(std::remove_if(seqs_.begin(), seqs_.end(), [](const SeqRef& s) { return s.subst != nullptr; }),
                    seqs_.end());
        // the resources' remove when listed (deleted at 0), else the delete
        auto* en = eng();
        bool listed = en && unitResources(*en).contains(player_);
        // N 0x1002edb0 / W 0x1002f100 / riwc 0x1003af90: remove 0x10005d2b answers true only when it deleted
        // the player (count at 0), then +0x58 = 0. a listed player others still hold comes back false, and a
        // clone (+0x24) or an object outside a scene (module interface not 0x3ea) deletes it (vt 0 with 1)
        // while the list keeps it: the last holder's remove later runs vt 0x28 on it and deletes it again.
        // the guard leaves it to the holders: deleted once, at the last remove.
        // ric 0x10035ba0: CResourcesManager::remove 0x100caf80 answers nothing, so +0x58 is not cleared when it
        // deleted the player: a clone or an object outside a scene then deletes it again (vt 0 on freed memory,
        // also at a count of 1); vt 0x90 removeCollisionsMonitoring follows on every path (animoDoneUnregistersAlways)
        const bool noClear = engine::game().animoDoneNoClear;
        bool deleteBranch = isClone || !container_ || container_->type() != TScene;
        // remove answers true (count 1 before): +0x58 = 0, so neither branch below does anything
        bool removed = !noClear && listed && unitResources(*en).uses(player_) == 1;
        if (listed && !removed && deleteBranch && strictMode()) {
            if (noClear && unitResources(*en).uses(player_) <= 1)
                strictCrash("CMC_Animo::done 0x10035ba0 (the player the resources' remove deleted is deleted again)");
            strictCrash(noClear ? "CMC_Animo::done 0x10035ba0 (a listed player deleted under its holders)"
                                : "CMC_Animo::done 0x1002edb0 (a listed player deleted under its holders)");
        }
        // a clone or outside a scene: deleted outright
        if (!removed && deleteBranch)
            touchFreedGfx(player_, "CMC_Animo::done 0x1002edb0 (delete of the CAnimo ~CButton 0x100a3130 deleted)");
        // in a scene, not a clone, +0x58 still set: vt 0xa4 removeCollisionsMonitoring (riwc vt 0x94),
        // the only place done lets go of the inspector. after a remove that deleted the player, and
        // on the delete branch, this object stays a notifier and the player's entry stays active
        // (~CGraphicsObject does not tell the inspector): freed memory once both are deleted.
        // ric's vt 0x90 runs on both branches, after the delete too (it only compares the pointer)
        if (engine::game().animoDoneUnregistersAlways || (!removed && !deleteBranch)) removeCollisionsMonitoring();
        if (!listed && !deleteBranch) {
            // not listed: +0x58 = 0 without a delete, the CAnimo6 lives on (no reference left)
            releasePlayer();
        } else {
            leavePlayer(listed);
        }
        // the mouse listener stays: done (N 0x1002edb0, W 0x1002f100, riwc 0x1003af90) never calls
        // removeMouseListener, only ~CMC_Animo does (+0x61 set; N 0x1002dba0, W 0x1002def0, riwc 0x100390b0,
        // detach here)
    }
    Object::done();
}

// CMC_Animo::removeSeq 0x1000163b
void Animo::removeSeq(const void* key) {
    for (auto it = seqs_.begin(); it != seqs_.end(); ++it)
        if (it->key == key) {
            seqs_.erase(it);
            return;
        }
}

void Animo::attach(std::shared_ptr<engine::AnnData> d) {
    flushRefs();
    dropFrameObjects();
    data_ = std::move(d);
    // Load3 makes the frame sounds anew: +0x254 pointed at one of the old ones
    slot_ = nullptr;
    own_ = std::make_shared<Own>();
    evs_ = {};
    if (!data_) return;
    loopCounters_.assign(data_->file.events.size(), 0);
    // only Load3 reads the fps, flags and opacity: the PAK and old layouts leave them
    if (data_->file.hasText) {
        author_ = data_->file.author;
        description_ = data_->file.description;
    }
    if (data_->file.layout == formats::AnnLayout::Nvp) {
        randomFrames_ = data_->file.word248;
        // the header's & 0xffff00, then | 0x200000 for the magics NV+ and NVP (Load3: N 0x100a9e80, W 0x100aa650 ->
        // +0x224; riwc 0x1000a980 at 0x1000b1dd -> +0x208; ric 0x1000a9d0; riu 0x100089d0 -> +0x1c4; risp 0x10009650
        // -> +0x258), so GetAnimoFlags and Save3's header dword carry it
        flags = data_->file.animoFlags();
        fps = (int)data_->file.fps;
        if (data_->file.header.size() > 0x1f) opacity = data_->file.header[0x1f];
    }
    loadTail();
}

// the end of CAnimo::Load(CXString) with +8 clear, whether the file opened or not: +0x1ec 0,
// +0x14 the name (file_ here), +0x220 getFirstEvent 0x10003486 (the first event that has frames,
// 0 for none), SetEventFrame(it, 0)
void Animo::loadTail() {
    frame = 0;
    int first = 0;
    for (int i = 0; i < numEvents(); i++)
        if (eventFrames(i) > 0) {
            first = i;
            break;
        }
    ev = first;
    setEventFrame(first, 0);
}

// ---- CAnimo -------------------------------------------------------------

const std::vector<formats::AnnEvent>& Animo::events() const {
    static const std::vector<formats::AnnEvent> none;
    if (evs_.has) return evs_.events;
    return data_ ? data_->file.events : none;
}

std::vector<formats::AnnEvent>& Animo::mutableEvents() {
    if (!evs_.has) {
        if (data_) evs_.events = data_->file.events;
        evs_.has = true;
    }
    return evs_.events;
}

int Animo::numEvents() const { return (int)events().size(); }
int Animo::numImages() const { return data_ ? (int)data_->file.images.size() : 0; }

int Animo::packState() const {
    // the PAK and old layouts leave +0xc4 as they found it or set it (PI2 / PI3)
    if (data_ && data_->file.layout != formats::AnnLayout::Nvp) return data_->file.animoCompression;
    if (!data_ || data_->file.images.empty()) return 0;
    return data_->file.images[0].packed.compression;
}

const formats::AnnEvent* Animo::event(int e) const {
    if (e < 0 || e >= numEvents()) return nullptr;
    return &events()[e];
}

// an old layout's ref read past its table (formats::AnnEvent::refGarbage): the dll goes
// through a pointer new[] or the heap left there. guarded as no ref
static void garbageRef(const formats::AnnEvent* E, int i) {
    if (E && E->refGarbage(i) && strictMode())
        strictCrash("CAnimo +0x1e0 (an old layout's frame ref past its table, CAnimo::Load(CFile*) 0x100abe30)");
}

// CAnimo::Flush N 0x100a7f40 walks +0x1e0[e][i] for every event and frame below its count
void Animo::flushRefs() const {
    if (!data_ || !strictMode()) return;
    for (auto& E : events())
        for (int i = 0; i < (int)E.imageIndex.size(); i++) garbageRef(&E, i);
}

const formats::AnnFrameRef* Animo::frameRecord(int e, int i) const {
    const formats::AnnEvent* E = event(e);
    garbageRef(E, i);
    if (!E || i < 0 || i >= (int)E->frames.size()) return nullptr;
    return &E->frames[i];
}

// GetNOFInEvent 0x10004c78
int Animo::eventFrames(int e) const {
    if (e == -1) e = ev;
    auto* E = event(e);
    return E ? (int)E->imageIndex.size() : 0;
}

// GetEventName 0x1000114f
std::string Animo::eventName(int e) const {
    if (e >= numEvents()) return "";
    if (e == -1) e = ev;
    auto* E = event(e);
    return E ? E->name : "";
}

// resolveEventName 0x100054d4: both sides upper cased
int Animo::eventByName(const std::string& n) const {
    std::string u = upper(n);
    for (int i = 0; i < numEvents(); i++)
        if (upper(events()[i].name) == u) return i;
    return -1;
}

// getFrameNo 0x100071d0
int Animo::eventNo(const std::string& n) const {
    for (int i = 0; i < numEvents(); i++)
        if (script::equalsIgnoreCase(events()[i].name, n)) return i;
    return 0;
}

// the frame's name buffer: a file frame's own, a reversed frame keeps its source's; a clone
// copies the frame records with their name pointers (0x100ae870), so the buffers are shared
std::pair<int, int> Animo::nameKey(int e, int fr) const {
    if (e >= 0 && e < (int)evs_.nameKeys.size() && fr >= 0 && fr < (int)evs_.nameKeys[e].size())
        return evs_.nameKeys[e][fr];
    return {e, fr};
}

std::string Animo::frameName(int e, int fr) const {
    auto* r = frameRef(e, fr);
    if (!r) return "";
    auto it = own_->names.find(nameKey(e, fr));
    return it != own_->names.end() ? it->second : r->name;
}

const formats::AnnFrameRef* Animo::frameRef(int e, int fr) const {
    auto* E = event(e);
    garbageRef(E, fr);
    if (!E || fr < 0 || fr >= (int)E->frames.size()) return nullptr;
    return &E->frames[fr];
}

const formats::Bitmap* Animo::imageBitmap(int i) const {
    if (!data_ || i < 0 || i >= numImages()) return nullptr;
    if (own_ && i < (int)own_->images.size() && own_->images[i]) return own_->images[i].get();
    return &data_->image(i);
}

formats::Bitmap* Animo::mutableImage(int i) {
    if (!data_ || i < 0 || i >= numImages()) return nullptr;
    if (!own_) own_ = std::make_shared<Own>();
    if ((int)own_->images.size() < numImages()) own_->images.resize(numImages());
    if (!own_->images[i]) own_->images[i] = std::make_shared<formats::Bitmap>(data_->image(i));
    return own_->images[i].get();
}

// CGraphicsObject::FlipH 0x1000745f: rows r and h - 1 - r swapped for r < h / 2, the pixels and the
// alpha when +0xb0 is set, then +0x8c toggled. FlipV 0x10005e20: each row mirrored (c and w - 1 - c
// for c < w / 2), +0x8d toggled. a compressed frame is decompressed first and packed again after,
// the data here is never packed. w and h are the frame's own (vtable 0xc4 / 0xc8)
void Animo::flipFrame(int i, bool rows) {
    touchFrame(i, rows ? "CAnimo6::FlipH 0x100afb30 (vt 0x94 of a CFrame ~CButton 0x100a3130 deleted)"
                       : "CAnimo6::FlipV 0x100afb70 (vt 0x98 of a CFrame ~CButton 0x100a3130 deleted)");
    formats::Bitmap* b = mutableFrame(i);
    if (!b) {
        // a null frame object of +0x228
        if (strictMode()) strictCrash("CAnimo6::FlipH 0x100afb30 (no frame)");
        return;
    }
    int w = b->w, h = b->h;
    bool al = b->hasAlpha();
    if (rows) {
        for (int r = 0; r < h / 2; r++)
            for (int c = 0; c < w; c++) {
                std::swap(b->px[(size_t)r * w + c], b->px[(size_t)(h - 1 - r) * w + c]);
                if (al) std::swap(b->alpha[(size_t)r * w + c], b->alpha[(size_t)(h - 1 - r) * w + c]);
            }
    } else {
        for (int r = 0; r < h; r++)
            for (int c = 0; c < w / 2; c++) {
                std::swap(b->px[(size_t)r * w + c], b->px[(size_t)r * w + w - 1 - c]);
                if (al) std::swap(b->alpha[(size_t)r * w + c], b->alpha[(size_t)r * w + w - 1 - c]);
            }
    }
    auto& f = rows ? own_->flipH : own_->flipV;
    if ((int)f.size() < numImages()) f.resize(numImages());
    f[i] = !f[i];
}

formats::Bitmap* Animo::mutableFrame(int i) {
    auto it = own_->rotated.find(i);
    return it != own_->rotated.end() ? &it->second : mutableImage(i);
}

// CAnimo6::redraw 0x100af47a (RiKN): after a frame's redraw the animo's +0x44, +0xb0 are the frame's, so a
// turned frame's copy, read by whoever goes through the animo. the width with them is the animo's +0x38,
// which only updateWithCurrentFrame 0x100015ff changes
const formats::Bitmap* Animo::frameBitmap(int i) const {
    auto it = own_->rotated.find(i);
    return it != own_->rotated.end() ? &it->second : imageBitmap(i);
}
int Animo::frameW(int i) const {
    auto it = own_->rotated.find(i);
    return it != own_->rotated.end() ? it->second.w : imageW(i);
}
int Animo::frameH(int i) const {
    auto it = own_->rotated.find(i);
    return it != own_->rotated.end() ? it->second.h : imageH(i);
}

bool Animo::turnOfFrame(float& angle, float& sx, float& sy) const {
    if (!own_ || own_->rotated.find(image) == own_->rotated.end()) return false;
    angle = rotAngle_;
    sx = rotSx_;
    sy = rotSy_;
    return true;
}

formats::Bitmap* Animo::gobjData44() {
    if (data44Own_) return data44_.get();
    if (data44Frame_ < 0) return nullptr;
    return mutableFrame(data44Frame_);
}

const formats::Bitmap* Animo::currentBitmap() const {
    const formats::Bitmap* b = frameBitmap(image);
    if (!b || own_->rotated.find(image) == own_->rotated.end() || (b->w == w_ && b->h == h_)) return b;
    if (strideViewOf_ != b || strideViewW_ != w_ || strideViewH_ != h_) {
        strideView_ = formats::Bitmap{};
        strideView_.w = w_;
        strideView_.h = h_;
        const size_t n = (size_t)std::max(w_, 0) * std::max(h_, 0);
        strideView_.px.assign(b->px.begin(), b->px.begin() + (std::ptrdiff_t)std::min(n, b->px.size()));
        strideView_.px.resize(n, 0);
        if (b->hasAlpha()) {
            strideView_.alpha.assign(b->alpha.begin(), b->alpha.begin() + (std::ptrdiff_t)std::min(n, b->alpha.size()));
            strideView_.alpha.resize(n, 0);
        }
        strideViewOf_ = b;
        strideViewW_ = w_;
        strideViewH_ = h_;
    }
    return &strideView_;
}

const Animo::Own::Geo* Animo::geoOf(const std::shared_ptr<Own>& o, int i) {
    if (!o || i < 0 || i >= (int)o->geo.size() || !o->geo[i].set) return nullptr;
    return &o->geo[i];
}
int Animo::imageX(int i) const { auto* g = geoOf(own_, i); return g ? g->x : data_->file.images[i].x; }
int Animo::imageY(int i) const { auto* g = geoOf(own_, i); return g ? g->y : data_->file.images[i].y; }
int Animo::imageW(int i) const { auto* g = geoOf(own_, i); return g ? g->w : data_->file.images[i].w; }
int Animo::imageH(int i) const { auto* g = geoOf(own_, i); return g ? g->h : data_->file.images[i].h; }

Animo::ImageState Animo::imageState(int i) const {
    ImageState st;
    if (!data_ || i < 0 || i >= numImages()) return st;
    if (own_ && i < (int)own_->images.size()) st.bmp = own_->images[i];
    if (auto* g = geoOf(own_, i)) st.geo = true, st.x = g->x, st.y = g->y, st.w = g->w, st.h = g->h;
    return st;
}

void Animo::setImageState(int i, const ImageState& st) {
    if (!data_ || i < 0 || i >= numImages()) return;
    if (!own_) own_ = std::make_shared<Own>();
    if ((int)own_->images.size() < numImages()) own_->images.resize(numImages());
    if ((int)own_->geo.size() < numImages()) own_->geo.resize(numImages());
    own_->images[i] = st.bmp;
    own_->geo[i] = Own::Geo{st.geo, st.x, st.y, st.w, st.h};
}

// what FUN_100c06d0 leaves on the frame image: +0x44/+0xb0 replaced, setSize 0x1000597f,
// then CGraphicsObject::Move 0x1000555b on the image's own position
void Animo::replaceImage(int i, formats::Bitmap bmp, int dx, int dy) {
    if (!data_ || i < 0 || i >= numImages()) return;
    int x = imageX(i) + dx, y = imageY(i) + dy, w = bmp.w, h = bmp.h;
    if (!own_) own_ = std::make_shared<Own>();
    if ((int)own_->images.size() < numImages()) own_->images.resize(numImages());
    if ((int)own_->geo.size() < numImages()) own_->geo.resize(numImages());
    own_->images[i] = std::make_shared<formats::Bitmap>(std::move(bmp));
    own_->geo[i] = Own::Geo{true, x, y, w, h};
}

bool Animo::readyToDraw() {
    if (!data_ || image < 0 || image >= numImages()) return true;
    if (own_ && image < (int)own_->images.size() && own_->images[image]) return true;
    return data_->ready(image);
}

// CAnimo::Set 0x100ad360 (N 0x100ad360 / W 0x100adb30): only img < +0x210 (signed, jge) is
// tested, so a negative img is written to +0x214 and updateWithCurrentFrame 0x100ab520 reads
// frames[img] (vt 0x4c) before the array: a crash, guarded here. no caller passes one:
// SetEventFrame 0x100ad7d0 hands the event's u16 image index, the static filter's apply
// 0x1008cf40 and restore 0x1008cbd0 Current(), which is negative only while +0x214 is -1, and
// there apply's GetFrame(Current()) vt 0x48 already went through null or before the array
void Animo::set(int img, bool notifyTick) {
    if (img < 0 && img < numImages() && strictMode()) strictCrash("CAnimo::Set 0x100ad360 (image below 0)");
    if (img < 0 || img >= numImages()) return;
    touchFrame(img, "CAnimo::Set 0x100ad360 (updateWithCurrentFrame: vt 0x4c of a CFrame ~CButton 0x100a3130 deleted)");
    const int rr = gfx::regionDll();
    // risp 0x1000a600: the box before (always taken); riu 0x1000a340: Invalidate (vt 0x94) while visible
    const gfx::Rect before = rr == 1 || rr == 3 ? boundingBox() : gfx::Rect{};
    // model 3 (ric 0x1000bda0, riwc 0x1000bd10): the box before, Invalidate() while visible; after the frame a second one only when the box
    // changed
    if ((rr == 2 || rr == 3) && visible) gfx::Canvas::gfxInvalidate(*this);
    image = img;
    if (engine::game().animoSetNotifyLast) {
        // risp's Set(int) 0x1000a600 (listing 0x1000a845): the frame's size, position and buffers first, then the
        // CPlayable side's notify(2) (vt 0x98); it has no bool, every caller's frame change is told
        updateWithCurrentFrame();
        if (rr == 1 && visible) {
            // 0x1000a777..0x1000a834: the new box alone when the old one is empty, else their Sum; visible: x0 / y0
            // not below 0, x1 / y1 not past the screen's Width / Height (the window's refresh screen +0x98, vt 0x64 /
            // 0x68), Invalidate unless lockCanvas's +0x124
            gfx::Rect r = gfx::isEmptyRect(before) ? boundingBox() : gfx::rectSum(boundingBox(), before);
            if (r.x0 < 0) r.x0 = 0;
            if (r.y0 < 0) r.y0 = 0;
            if (canvas3c) {
                r.y1 = std::min(r.y1, canvas3c->height);
                r.x1 = std::min(r.x1, canvas3c->width);
            }
            regionInvalidate(r);
        }
        if (notifyTick) notify(2);
        return;
    }
    if (notifyTick) notify(2);
    updateWithCurrentFrame();
    if (rr == 2 && visible) gfx::Canvas::gfxInvalidate(*this);
    if (rr == 3 && visible) {
        const gfx::Rect after = boundingBox();
        if (after.x0 != before.x0 || after.y0 != before.y0 || after.x1 != before.x1 || after.y1 != before.y1)
            gfx::Canvas::gfxInvalidate(*this);
    }
}

// CAnimo::updateWithCurrentFrame 0x100015ff
void Animo::updateWithCurrentFrame() {
    if (image < 0 || image >= numImages()) return;
    // riu 0x1000ae30: +0x9c = the frame's +0x9c, decoded while the frame is the drawn one (+0x1cc, CAnimo6::Redraw
    // 0x1000b510), its packed stream otherwise
    rleViewDecoded_ = engine::game().animoRleDrawnDecoded && drawnImage_ == image;
    w_ = frameW(image);
    h_ = frameH(image);
    px_ = imageX(image);
    py_ = imageY(image);
    if (auto* r = frameRef(ev, frame)) {
        px_ += r->dx;
        py_ += r->dy;
    }
}

// CAnimo::SetEventFrame(int, int) 0x10007798, the offset per game (animo_<game>.cpp)
void Animo::setEventFrame(int e, int fr) {
    static const bool traceApos = std::getenv("BLOOMOO_TRACEAPOS") != nullptr;
    if (traceApos && dllTraceOn()) {
        char line[96];
        std::snprintf(line, sizeof line, "%08x %08x %08x %08x %08x %08x", (unsigned)e, (unsigned)fr, (unsigned)px_, (unsigned)py_,
                      (unsigned)gx_, (unsigned)gy_);
        dllTrace("apos", line);
    }
    if (engine::game().animoSetEventFrameRaw) {
        // riu 0x10006490: e < +0x1bc and fr < the event's count, both signed: a negative one reads before
        // +0x184 or before the event's image list (-1 included)
        if ((e < 0 || (fr < 0 && e < numEvents())) && strictMode())
            strictCrash("CAnimo::SetEventFrame 0x10006490 (index below 0)");
    } else {
        if (e == -1) e = ev;
        if (fr == -1) fr = 0;
        // 0x100ad7d0 compares both signed against the counts only: below -1 reads before +0x1dc or
        // before the event's image list
        if ((e < 0 || (fr < 0 && e < numEvents())) && strictMode())
            strictCrash("CAnimo::SetEventFrame 0x100ad7d0 (index below -1)");
    }
    auto* E = event(e);
    if (!E || fr < 0 || fr >= (int)E->imageIndex.size()) return;
    if (gfx::regionDll() == 3 && visible) {
        // model 3 (ric 0x10007450, riwc 0x100074e0): visible: Invalidate() (slot 0x100 / 0x104), then the canvas's Invalidate(the box) (slot 0x100):
        // the same box twice, before anything changes
        gfx::Canvas::gfxInvalidate(*this);
        regionInvalidate(boundingBox());
    } else if (gfx::regionDll() && visible) {
        // risp 0x10006210 / riu 0x10006490: with the CURRENT event's image table (+0x1f0[+0x254] +0x22) and the
        // current image (+0x248) equal to that table's entry at the new frame, the box as it is is invalidated
        // (visible, no lockCanvas, a canvas). an entry past the current event's frames is read as it lies in the
        // dll; here it does not match
        const auto* C = event(ev);
        if (C && fr < (int)C->imageIndex.size() && image == C->imageIndex[fr]) regionInvalidate(boundingBox());
    }
    int img = E->imageIndex[fr];
    if (state == 0) playFrameSound(e, fr);
    if (auto* r = frameRef(e, fr)) {
        engine::game().frameOffset(px_, py_, baseX_, baseY_, r->dx, r->dy);
        if (engine::game().frameExtra && r->extraPtr) engine::game().frameExtra(r->extra, rotAngle_, rotSx_, rotSy_);
        // riwc 0x100075ea: only while +0xf8 is still 0xff (cmp before the store 0x10007600); a
        // value a frame set stays for the frames after
        if (!engine::game().frameOpacityOnlyWhenUnset || opacity == 0xff) {
            opacity = r->opacity;
            if (opacity == 0xff) opacity = E->opacity();
        }
    }
    // CGraphicsObject::tickBack 0x100ba260 (RiKN) on the frame about to show, its original comes back
    if (ev != e || frame != fr) own_->rotated.erase(img);
    ev = e;
    frame = fr;
    set(img, true);
}

// PlaySoundFX N 0x100a8bd0 / W 0x100a93a0. with 0x400000 the frame's name is streamed: the old
// CSndStream (+0x1e8) stopped and deleted, a new one played. otherwise the frame's preloaded
// CSound (+0x1e4, none for run time events): the one in +0x254 is stopped with notify (vtable
// 0x48(1)), the frame's takes its place and plays. a frame sound +0x254 lets go of keeps playing
void Animo::playFrameSound(int e, int fr) {
    auto* r = frameRef(e, fr);
    if (!r || r->sound.empty()) return;
    bool stream = flags & 0x400000;
    if (!stream && e < (int)evs_.noSound.size() && evs_.noSound[e]) return;
    auto* en = eng();
    if (!en) return;
    if (stream) {
        // a CSndStream, outside the CSoundManager
        if (stream_) stream_->stop(false);
        // (the old one is deleted before the new one's file is read)
        stream_.reset();
        stream_ = makeStream(*en, r->sound);
        streamSound_ = r->sound;
        streamOpens_++;
        // CSndStream::Play(false)
        stream_->play();
    } else {
        // a preloaded frame sound is a CSound4 made by Load3 0x1000447b with the (CWindow, CXString,
        // bool, bool) ctor 0x10002ce3 (flush false, preload true), which adds it to the
        // CSoundManager: scene PAUSE / RESUME and the manager pass reach it. one per frame, made
        // here on its first play. a full path with ';' is a CRandomizedSound (ctor 0x100ec150, the
        // same flags): a CSound4 per token of the path split on ';' (CStringTokenizer), a token
        // without ':' gets the Wavs folder again. the dll's Wavs folder is a full path
        // (preinitializeApplication 0x100016ae, CPath::GetFullPath("Wavs")), so the first token
        // keeps its one prefix and every token is Wavs\token
        auto& own = *own_;
        auto& p = own.frameSounds[{e, fr}];
        if (engine::game().animoFrameSoundRisp) {
            // risp's PlaySoundFX 0x10006970: Load3 0x10009650 made a CSound4 only for a name with no ';' (the slot of
            // one with ';' stays 0). a name with ';' makes its sound anew on every play: the slot's old one deleted
            // (+0x284 cleared when it was that one), the name split by GetToken 0x10054460 (strtok over ";"), and a
            // CSound4 of GetSoundFXFullPath(token[rand() % count]) (msvcrt rand). then, with a sound in the slot, the
            // one in +0x284 stopped (stop 0x10052110: Stop, no notify) and the slot's Play 0x10051fb0 from 0
            if (r->sound.find(';') != std::string::npos) {
                if (slot_ == p.get()) slot_ = nullptr;
                p.reset();
                // GetToken(";", first) 0x10054460 (strtok over a copy, the crt's one saved place): the tokens counted up to
                // the first empty one, then read again into the array
                std::vector<std::string> toks;
                for (std::string t = script::getTokenRisp(r->sound, ";", true); !t.empty();
                     t = script::getTokenRisp(r->sound, ";", false))
                    toks.push_back(t);
                if (!toks.empty()) {
                    const int pick = crtRand() % (int)toks.size();
                    p = std::make_unique<engine::SoundPlayer>(en->clock(), en->mixer(), &en->sounds());
                    p->setData(en->resources().sound(engine::resolveSoundFX(toks[(size_t)pick])));
                    applySoundSettings(*p);
                }
            } else if (!p) {
                p = std::make_unique<engine::SoundPlayer>(en->clock(), en->mixer(), &en->sounds());
                p->setData(en->resources().sound(engine::resolveSoundFX(r->sound)));
                applySoundSettings(*p);
            }
            if (!p) return;
            if (slot_) slot_->stop(false);
            slot_ = p.get();
            slot_->play();
            return;
        }
        if (!p) p = makeFrameSound(*en, r->sound);
        // the old +0x254 stopped with notify (vtable 0x48), the frame's in its place, Play
        // (vtable 0xc4: from the kept position)
        if (slot_) slot_->stop(true);
        slot_ = p.get();
        slot_->playFromKept();
        return;
    }
}

// a CSndStream of the frame's sound, outside the CSoundManager (GetSoundFXFullPath 0x10004322)
std::unique_ptr<engine::SoundPlayer> Animo::makeStream(engine::Engine& en, const std::string& sound) const {
    auto p = std::make_unique<engine::SoundPlayer>(en.clock(), en.mixer(), nullptr);
    p->setData(en.resources().sound(engine::resolveSoundFX(sound)));
    return p;
}

// the frame's CSound as PlaySoundFX makes it on its first play (the comment there)
std::unique_ptr<engine::SoundPlayer> Animo::makeFrameSound(engine::Engine& en, const std::string& sound) const {
    std::unique_ptr<engine::SoundPlayer> p;
    if (sound.find(';') == std::string::npos) {
        p = std::make_unique<engine::SoundPlayer>(en.clock(), en.mixer(), &en.sounds());
        p->setData(en.resources().sound(engine::resolveSoundFX(sound)));
    } else {
        p = std::make_unique<engine::SoundPlayer>(en.clock(), en.mixer(), nullptr);
        std::vector<std::unique_ptr<engine::SoundPlayer>> kids;
        for (const std::string& t : script::tokenize(sound, ";")) {
            auto k = std::make_unique<engine::SoundPlayer>(en.clock(), en.mixer(), &en.sounds());
            k->setData(en.resources().sound(t.find(':') != std::string::npos ? platform::Vfs::normalize(t)
                                                                             : engine::resolveSoundFX(t)));
            kids.push_back(std::move(k));
        }
        p->makeRandomized(std::move(kids));
    }
    applySoundSettings(*p);
    return p;
}

// CAnimo6::setVolume 0x10002aea / setPanning 0x10002ea0 / setFrequency 0x10005e02 set each
// preloaded frame CSound; the ones made later get the last values
void Animo::applySoundSettings(engine::SoundPlayer& s) const {
    if (own_->hasVolume) s.setVolume(own_->volumeCb);
    if (own_->hasPan) s.setPan(own_->panCb);
    if (own_->hasFreq) s.setFrequency(own_->freq);
}

// CAnimo::SetEventFrame(int, CXString) 0x10006edd: frame by its name
int Animo::setEventFrame(int e, const std::string& name) {
    // riu 0x1000a580: no GetEventNo
    if (e == -1 && !engine::game().animoSetEventFrameRaw) e = ev;
    std::string u = upper(name);
    int n = eventFrames(e);
    for (int i = 0; i < n; i++) {
        auto* r = frameRef(e, i);
        // GetName(e, i, "Default") (N 0x100aaeb0, W 0x100ab680, riwc 0x1000bb80, ric 0x1000bc10, riu 0x1000a1b0,
        // risp 0x1000a4c0, all the same): a frame record with a name pointer gives its name, but an empty one leaves
        // the default "Default"; no record or no name pointer: the default is "Default", so Format("Frame %d", i)
        std::string nm;
        if (r && r->namePtr) {
            nm = frameName(e, i);
            if (nm.empty()) nm = "Default";
        } else {
            nm = "Frame " + std::to_string(i);
        }
        if (upper(nm) == u) {
            setEventFrame(e, i);
            return i;
        }
    }
    return -1;
}

// CAnimo::SetFrame 0x10002bf3: raw image, no event offset, no signal
void Animo::setFrame(int img) {
    // img < +0x210 signed only (N 0x100ad0a0, W 0x100ad870): a negative one reads before +0x228
    if (img < 0 && strictMode()) strictCrash("CAnimo::SetFrame 0x100ad0a0 (image below 0)");
    if (img < 0 || img >= numImages()) return;
    touchFrame(img, "CAnimo::SetFrame 0x10002bf3 (a CFrame ~CButton 0x100a3130 deleted)");
    // risp 0x10006390 / riu 0x10006600 (riu: +0x108 = 1 first): the box before when the current image is one
    // (0 <= +0x248 < the count), the frame applied, then the new box alone or the Sum, invalidated while visible
    const int rr = gfx::regionDll();
    // model 3 (ric 0x100075c0, riwc 0x10007650) the same
    if (rr >= 2) invalidated108 = true;
    const gfx::Rect before = rr && image >= 0 && image < numImages() ? boundingBox() : gfx::Rect{};
    image = img;
    w_ = frameW(img);
    h_ = frameH(img);
    px_ = imageX(img);
    py_ = imageY(img);
    if (rr && visible) regionInvalidate(gfx::isEmptyRect(before) ? boundingBox() : gfx::rectSum(boundingBox(), before));
}

// CAnimo::Next 0x1000570e
int Animo::next() {
    // risp CAnimo::Next 0x10007360 (listing 0x10007399..0x100073c1) / riu 0x10006f60 (0x10006fc4): the box as it
    // is, invalidated while visible (+0x68 / +0x48 1, no lockCanvas)
    if (gfx::regionDll() && visible) regionInvalidate(boundingBox());
    int old = image;
    if (numImages() <= 0) return 0;
    auto* E = event(ev);
    if (!E) {
        setEventFrame(ev, frame);
        return image != old;
    }
    int count = (int)E->imageIndex.size();
    int n = frame + 1;
    auto canChain = [&]() {
        auto* nx = event(ev + 1);
        return nx && !nx->imageIndex.empty();
    };
    if (E->loopEnd() == 0) {
        if (n == count) {
            n = frame;
            if (!(flags & 0x800000)) {
                stop(true);
                return 0;
            }
            if (canChain()) {
                ev++;
                n = 0;
            }
        }
        setEventFrame(ev, n);
        return image != old;
    }
    if (n <= E->loopEnd()) {
        setEventFrame(ev, n);
        return image != old;
    }
    uint32_t fl = E->flags();
    if (fl & 0x20000) {
        n = frame - 1;
        reverse = true;
    } else if (!(fl & 0x100000) || soundBusy()) {
        auto* C = event(ev);
        if (C->loopCount() == 0) {
            n = C->loopStart();
        } else {
            loopCounters_[ev]++;
            if (loopCounters_[ev] < C->loopCount()) {
                n = C->loopStart();
            } else {
                loopCounters_[ev] = 0;
                stop(true);
            }
        }
    } else {
        int cnt = eventFrames(ev);
        if (n == cnt) {
            if (flags & 0x800000) {
                if (canChain()) {
                    ev++;
                    n = 0;
                } else {
                    // risp 0x10007360 too (listing 0x10007475..0x100074ca, the same as riu 0x1000707b..0x100070d0):
                    // Stop (vt 0x30 with 1) and return 0, the event not moved
                    stop(true);
                    return 0;
                }
            } else {
                stop(true);
            }
        } else if (n + 1 < cnt) {
            n = n + 1;
        } else if (flags & 0x800000) {
            if (canChain()) {
                ev++;
                n = 0;
            }
        } else {
            stop(true);
        }
    }
    // handlers run by stop() may have switched the event, the original re-reads it here
    setEventFrame(ev, n);
    return image != old;
}

// CAnimo::Prev 0x10002e5f
int Animo::prev() {
    int old = image;
    if (numImages() <= 0) return 0;
    auto* E = event(ev);
    int n = frame;
    if (!E) {
        if (n >= 0) setEventFrame(ev, n);
        return image != old;
    }
    n = frame - 1;
    if (E->loopEnd() != 0) {
        if (n < E->loopStart()) {
            uint32_t fl = E->flags();
            if (fl & 0x20000) {
                n += 2;
                reverse = false;
            } else if ((fl & 0x100000) && !soundBusy()) {
                if (n == 0) {
                    stop(true);
                    if (auto* C = event(ev)) n = C->loopEnd();
                }
            } else {
                n = E->loopEnd();
            }
        }
    } else if (n < 0) {
        stop(true);
        return 0;
    }
    if (n >= 0) setEventFrame(ev, n);
    return image != old;
}

// CAnimo::Play(_animoevent, int, int) 0x10003c01
void Animo::play(int e, int fr) {
    // risp CAnimo::Play 0x10007a70 / riu 0x100074c0: Invalidate (vt 0x8c / 0x94) first, unless lockCanvas's +0x124 /
    // +0xec (never set)
    if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*this);
    // e < +0x21c signed only (0x100ae510): a negative one reads before +0x1dc
    if (e < 0 && strictMode()) strictCrash("CAnimo::Play 0x100ae510 (event below 0)");
    auto* E = event(e);
    if (!E || E->imageIndex.empty()) return;
    if (state == 0) {
        if (flags & 0x40000) return;
        if (auto* C = event(ev); C && (C->flags() & 0x40000)) return;
    }
    if (ev >= 0 && ev < (int)loopCounters_.size()) loopCounters_[ev] = 0;
    lastPlayed = e;
    ev = e;
    if (!visible) setVisible(true);
    if (fps == 0) fps = 15;
    state = 0;
    if (!engine::game().animoNoPlayableStatus) pstatus = 1;
    setEventFrame(e, fr);
    notify(1);
}

// CAnimo::Play(CXString, int, int) 0x10001992
void Animo::play(const std::string& name, int fr) {
    int e = eventByName(name);
    if (e != -1) play(e, fr);
}

// CAnimo::play 0x100013c5: restarts the current event
void Animo::playCurrent() { play(ev, 0); }

// CAnimo::Continue N 0x100a8e60 / W 0x100a9630 (vtable 0x138, stub 0x10006f2d): the current event
// (+0x220, below +0x21c signed) with frames takes its own fps (+0x2e, 0 is 15), playing (+0x238 0,
// +0x174 1), then Next (vtable 0x160, W 0x164). no caller in either dll
void Animo::continuePlay() {
    if (ev < 0 && strictMode()) strictCrash("CAnimo::Continue 0x100a8e60 (event below 0)");
    auto* E = event(ev);
    if (ev >= numEvents() || !E || E->imageIndex.empty()) return;
    int f = 0;
    if (E->raw.size() >= 0x32) std::memcpy(&f, E->raw.data() + 0x2e, 4);
    fps = f == 0 ? 15 : f;
    state = 0;
    if (!engine::game().animoNoPlayableStatus) pstatus = 1;
    next();
}

// CAnimo::playReverse 0x100070ef: plays NAME_reverse, built on the first call from NAME with
// the frames in the opposite order (AddEvent 0x10004782). a frame of -1 starts as far from the
// end as the current frame is from the start
void Animo::playReverse(const std::string& name, int fr) {
    static const std::string suffix = "_reverse";
    int e = -1;
    if (name.size() > 9 && name.compare(name.size() - 8, 8, suffix) == 0) {
        e = eventByName(name);
        fr = frame;
    }
    if (e == -1) {
        e = eventByName(name + suffix);
        if (e == -1) {
            int src = eventByName(name);
            if (src == -1) return;
            auto& evs = mutableEvents();
            formats::AnnEvent r = evs[src];
            r.name = name + suffix;
            // +0x3b and +0x3f are cleared, the rest of the record is copied
            if (r.raw.size() >= 0x43) std::fill(r.raw.begin() + 0x3b, r.raw.begin() + 0x43, 0);
            // (+0x39 and +0x3a are never written in the new[0x43] record: the heap's, the source's here)
            std::reverse(r.imageIndex.begin(), r.imageIndex.end());
            std::reverse(r.frames.begin(), r.frames.end());
            int n = (int)r.frames.size();
            // N 0x100adfd0 / W 0x100ae7c0: frame i takes +0x14, +0x18, +8, +0xa and a new copy of the
            // name (+0) and of the sound name (+0x10) of source frame n - 1 - i; the rest is
            // AddEvent's fresh record. so a reversed frame's name is a buffer of its own
            std::vector<std::pair<int, int>> keys;
            int fk = own_->freshNameKey--;
            for (int i = 0; i < n; i++) {
                auto& f = r.frames[(size_t)i];
                f.extraPtr = 0;
                f.extra.clear();
                f.unk0c = 0xffffffff;
                f.unk19 = 0;
                f.unk1a = 0;
                keys.push_back({fk, i});
                if (!f.namePtr) {
                    // strlen of the source frame's null name pointer
                    if (strictMode()) strictCrash("CAnimo::playReverse 0x100adfd0 (unnamed frame)");
                    continue;
                }
                own_->names[{fk, i}] = frameName(src, n - 1 - i);
            }
            evs.push_back(std::move(r));
            loopCounters_.push_back(0);
            evs_.noSound.resize(evs.size());
            evs_.noSound.back() = true;
            if ((int)evs_.nameKeys.size() < (int)evs.size()) evs_.nameKeys.resize(evs.size());
            evs_.nameKeys.back() = std::move(keys);
            playReverse(name, fr);
            return;
        }
    }
    int n = eventFrames(e);
    if (fr == -1) fr = n - frame;
    if (frame < n) play(e, fr);
}

// CAnimo::StopNoNotify 0x100075d1: the stream always stops, a preloaded frame sound only
// when neither the event nor the file has 0x80000
void Animo::stopNoNotify() {
    if (state != 0) return;
    auto* E = event(ev);
    if (stream_) stream_->stop(false);
    // the event's flags are read without a check
    if (!E && strictMode()) strictCrash("CAnimo::StopNoNotify 0x100a8ef0 (no event)");
    if (E && (E->flags() & 0x100)) setVisible(false);
    state = 1;
    if (!engine::game().animoNoPlayableStatus) pstatus = 0;
    // +0x254 stopped with notify (vtable 0x48(1)) and let go of, unless the event or the file has 0x80000
    if (E && !(E->flags() & 0x80000) && !(flags & 0x80000) && slot_) {
        slot_->stop(true);
        slot_ = nullptr;
    }
}

// CAnimo::stop(bool) 0x1000248c: Stop() acts only while playing, the finish signal always fires
void Animo::stop(bool notifyFinish) {
    if (state == 0) stopNoNotify();
    if (notifyFinish) notify(3);
}

// CAnimo::Pause 0x10006cbc / Resume 0x10004fc5, no signal
// Pause N 0x100a8fc0: +0x238 0 to 2, +0x174 2. Resume 0x100a8ff0: 2 to 0, +0x174 1
void Animo::pause() {
    if (state == 0) {
        state = 2;
        if (!engine::game().animoNoPlayableStatus) pstatus = 2;
    }
}

void Animo::resume() {
    if (state == 2) {
        state = 0;
        if (!engine::game().animoNoPlayableStatus) pstatus = 1;
    }
}

Value Animo::isPausedRunner() const {
    // getAnimo, getStatus (vtable 0x60 of +0x158) & 2
    return Value::ofBool((player_->pstatus & 2) == 2);
}

// CAnimo6::show 0x1000609b: a file not loaded yet is loaded now (CAnimo::Load on this player)
void Animo::show() {
    if (!data_ && !file_.empty())
        if (auto* en = eng()) {
            std::string path = engine::resolveFile(file_, container_ ? container_->fileDir() : "");
            loadAnnFile(en->resources().ann(path, packState()));
        }
    setVisible(true);
}

// CAnimo6::hide 0x100031a2: releaseAfterUse (FLUSHAFTERPLAYED, toRelease in the ctor) runs
// CAnimo6::flush 0x100030df = CAnimo::Flush first, then Visible(false)
void Animo::hide() {
    if (flushAfterPlayed) flush();
    setVisible(false);
}

// CAnimo::Flush 0x100a7f40: events and frames freed, image and frame -1, the global position
// (0, 0), stopped, the stream deleted, not loaded any more (SHOW loads the file again)
void Animo::flush() {
    touchFrames("CAnimo::Flush 0x100a7f40 (delete of a CFrame ~CButton 0x100a3130 deleted)");
    flushRefs();
    data_.reset();
    own_ = std::make_shared<Own>();
    evs_ = {};
    loopCounters_.clear();
    image = -1;
    frame = -1;
    gx_ = gy_ = 0;
    state = 1;
    pstatus = 0;
    drawnImage_ = -1;  // +0x22c 0
    stream_.reset();
    // the frame sounds went with the old frames here
    slot_ = nullptr;
}

// CGraphicsObject::Visible 0x10006f82 (risp 0x10020670 / riu 0x10024760: +0x68 / +0x48 = v, then Invalidate,
// vt 0x8c / 0x94, the box whether shown or hidden)
void Animo::setVisible(bool v) {
    visible = v;
    if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*this);
}

// SetGlobalPosition 0x1000631b: the anchor is subtracted; a monitored object (+0x140) tells
// (riu 0x10005010, SetPosition 0x10005050 and Move 0x100050d0: always, GameProfile::collisionNotifyAlways)
// the collision inspector (onPositionChanged, vtable 0x30)
void Animo::setGlobalPosition(int x, int y) {
    gx_ = x - anchorX;
    gy_ = y - anchorY;
    if (monitorCollisions || engine::game().collisionNotifyAlways)
        if (auto* en = eng()) en->collisions().onPositionChanged(this);
}

// CAnimo::SetPosition(int, int) 0x100ab910: CFrame::SetPosition 0x100016db on each of the +0x210
// frame images (offset +0x15c = 0, header position +0x164 = (x, y), then the image's own
// position), +0x7c/+0x80 = the current image's header position, the collision notice. the
// global position (+0x230) is not touched, so the frames are now drawn at it plus (x, y)
void Animo::setFramePositions(int x, int y) {
    touchFrames("CAnimo::SetPosition 0x100ab910 (CFrame::SetPosition of a CFrame ~CButton 0x100a3130 deleted)");
    int n = numImages();
    if (n > 0) {
        if (!own_) own_ = std::make_shared<Own>();
        if ((int)own_->images.size() < n) own_->images.resize(n);
        if ((int)own_->geo.size() < n) own_->geo.resize(n);
        for (int i = 0; i < n; i++) own_->geo[i] = Own::Geo{true, x, y, imageW(i), imageH(i)};
    }
    if (image >= 0 && image < n) {
        px_ = imageX(image);
        py_ = imageY(image);
    }
    if (monitorCollisions || engine::game().collisionNotifyAlways)
        if (auto* en = eng()) en->collisions().onPositionChanged(this);
}

// CAnimo::Move 0x10002f68: the same notification
void Animo::alwaysOnTop() {
    if (auto* en = eng()) en->canvas().setFlags(this, 1);
}

void Animo::move(int dx, int dy) {
    // risp CAnimo::Move 0x10004e70 / riu 0x100050d0: the box before and after the move, their Sum, Invalidate
    // (unless +0x124 / +0xec, lockCanvas's, which nothing sets); riu then +0x108 = 1
    const int rr = gfx::regionDll();
    const gfx::Rect before = rr ? boundingBox() : gfx::Rect{};
    gx_ += dx;
    gy_ += dy;
    if (rr) {
        regionInvalidate(gfx::rectSum(boundingBox(), before));
        // model 3 (ric 0x10005f10, riwc 0x10006180) the same, no lockCanvas test, +0x11c = 1
        if (rr >= 2) invalidated108 = true;
    }
    if (monitorCollisions || engine::game().collisionNotifyAlways)
        if (auto* en = eng()) en->collisions().onPositionChanged(this);
}

// CMC_Scene::monitorCollisions 0x100036e8: only while +0x140 is clear: observer added, object
// monitored, +0x140 = the alpha choice
void Animo::sceneMonitorCollisions(bool alpha) {
    // the player of +0x58 is monitored, the CMC_Animo is the observer
    Animo* p = player_;
    // risp 0x1003ad80 / riu 0x10067130 test nothing: addNotifier, addMonitoredObject (a monitored one takes the new
    // alpha choice, risp 0x10013520 / riu 0x10014260) and the scene's list, every call (both modes)
    if (p->monitorCollisions && !engine::game().sceneMonitorEveryCall) return;
    auto* en = eng();
    if (!en) return;
    en->collisions().addNotifier(this);
    en->collisions().addMonitoredObject(p, alpha);
    // ric 0x10095bc0: vt 0x34 with 1, whatever the alpha choice
    p->monitorCollisions = alpha || engine::game().monitorFlagAlwaysSet;
}

// CMC_Animo::removeCollisionsMonitoring 0x10005f51 -> CMC_Scene::removeMonitorCollisions 0x100050fb
void Animo::removeCollisionsMonitoring() {
    auto* en = eng();
    if (!en) return;
    en->collisions().removeNotifier(this);
    en->collisions().removeMonitoredObject(player_);
}

bool Animo::collisionMonitored() const {
    auto* en = eng();
    auto* m = en ? en->collisions().find(player_) : nullptr;
    return m && m->active;
}

bool Animo::collisionAlpha() const {
    auto* en = eng();
    auto* m = en ? en->collisions().find(player_) : nullptr;
    return m && m->alpha;
}

// the CAnimo6 at +0x38/+0x3c and +0xb0 (the current frame's alpha, copied by
// updateWithCurrentFrame 0x100015ff)
const uint8_t* Animo::gfxAlpha() const {
    const formats::Bitmap* b = frameBitmap(image);
    return b && b->hasAlpha() ? b->alpha.data() : nullptr;
}

// risp's CAnimo::Set 0x1000a600 / SetFrame 0x10006390 copy the frame's +0xbc and riu's updateWithCurrentFrame
// 0x1000ae30 / SetFrame 0x10006600 its +0x9c, as the frame holds it: CFrame::LoadNew (risp 0x10003d10, riu
// 0x10003cf0) reads the file's alpha bytes there, a frame of compression 4 keeps them rle coded (+0xac / +0x8c their
// count) and only a draw decodes them (risp's CFrame::Redraw 0x100043e0 for that draw only, riu's 0x10004300 while it
// is the drawn frame: rleViewDecoded_). a frame a filter gave new buffers is decoded
const uint8_t* Animo::gfxAlphaBytes(size_t& n) const {
    n = 0;
    const formats::Bitmap* b = frameBitmap(image);
    if (!b || !b->hasAlpha()) return nullptr;
    n = b->alpha.size();
    // the packed reads are strict mode's only (the default keeps the decoded plane)
    if (!engine::game().annRleAlpha || !strictMode() || rleViewDecoded_ || !data_ || image < 0 || image >= numImages())
        return b->alpha.data();
    if (own_ && ((image < (int)own_->images.size() && own_->images[image]) || own_->rotated.count(image))) return b->alpha.data();
    const std::vector<uint8_t>& rle = data_->rleAlpha(image);
    if (rle.empty()) return b->alpha.data();
    n = rle.size();
    return rle.data();
}

// CMC_Animo::onCollision 0x100077f2 (N 0x1002e440, W 0x1002e790) / onCollisionFinished
// 0x10006f46 (N 0x1002e790, W 0x1002eae0): only for the moved object itself (a) and with a
// handler (flag 8 / 9): SIG^EVENT^LAST, SIG^OTHER, then SIG with two parameters, the
// getGraphicsObjectName 0x10003850 of a (this animo, N 0x1002e5f0) and of b, in that order into
// the CXArray (N 0x1002e643, 0x1002e659) (getSignalEvent 0x10005b78 on the upper cased current
// event). LAST is the other's name in onCollision; onCollisionFinished passes this object's own
// name (CMC_Object +0x10, LEA EDX, [EDI - 0x3c] at N 0x1002e80f, W 0x1002eb5f) where onCollision
// passes the other's (LEA EDX, [ESP + 0x24] at N 0x1002e4c8)
void Animo::collisionSignal(const char* sig, gfx::Drawable* a, gfx::Drawable* b, bool ownNameFirst) {
    if (engine::game().animoCollisionRisp) {
        // risp 0x10026190 / 0x10026330: no flag test; "onCollisionFinished^" + the event + "^" + the other's name
        // first in both, then the signal + "^" + the other's name, then the plain signal
        if (a != player_) return;
        std::string other = graphicsObjectName(container_, b, true);
        if (onSignal("ONCOLLISIONFINISHED^" + signalEvent(upper(player_->eventName(player_->ev))) + "^" + other))
            return;
        if (onSignal(std::string(sig) + "^" + other)) return;
        onSignal(sig);
        return;
    }
    if (!anyHandler(sig) || a != player_) return;
    std::string other = graphicsObjectName(container_, b, true);
    std::string base = std::string(sig) + "^";
    // riu's onCollisionFinished 0x1002dc80 is onCollision 0x1002da70 instruction for instruction: the other's name
    // (getGraphicsObjectName 0x100654d0 into [ESP + 0x10]) in both
    const std::string& last = ownNameFirst && !engine::game().animoCollisionNoArgs ? name() : other;
    if (onSignal(base + signalEvent(upper(player_->eventName(player_->ev))) + "^" + last)) return;
    if (onSignal(base + other)) return;
    // riu 0x1002da70 / 0x1002dc80: the plain signal, no parameters
    if (engine::game().animoCollisionNoArgs) {
        onSignal(sig);
        return;
    }
    std::string self = graphicsObjectName(container_, a, true);
    onSignal(sig, std::vector<std::string>{self, other});
}

void Animo::onCollision(gfx::Drawable* a, gfx::Drawable* b) { collisionSignal("ONCOLLISION", a, b, false); }
void Animo::onCollisionFinished(gfx::Drawable* a, gfx::Drawable* b) {
    collisionSignal("ONCOLLISIONFINISHED", a, b, true);
}

// CAnimo::GetPosition 0x100063c0: global + frame image position + event frame offset
int Animo::drawnX() const {
    if (image == -1) return 0;
    int x = gx_ + imageX(image);
    if (auto* r = frameRef(ev, frame)) x += r->dx;
    return x;
}

int Animo::drawnY() const {
    if (image == -1) return 0;
    int y = gy_ + imageY(image);
    if (auto* r = frameRef(ev, frame)) y += r->dy;
    return y;
}

// CXRect::Common 0x10004efd: nothing left is the zero rect
static gfx::Rect common(const gfx::Rect& a, const gfx::Rect& b) {
    gfx::Rect r{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
    if (r.x0 > r.x1 || r.y0 > r.y1) return {};
    return r;
}

// GetBoundingBox 0x10005c1d (N 0x100ad0b0 / W 0x100ad880): a clipping rect (relative to GetPosition)
// cuts it. the image is tested 0 <= +0x214 <= +0x210 (lst 0x100ad10f `jg`): an index equal to
// the count reads +0x228[count], past the array, and calls through what is there. no writer of
// +0x214 leaves it there (the ctors and Flush -1, Set and SetFrame below the count, the copies with
// the count): guard the empty rect, strictCrash
gfx::Rect Animo::boundingBox() const {
    gfx::Rect r;
    if (image >= 0 && image == numImages()) {
        if (strictMode()) strictCrash("CAnimo::GetBoundingBox 0x100ad0b0 (+0x228[+0x210], past the frames)");
    } else if (image >= 0 && image < numImages()) {
        touchFrame(image, "CAnimo::GetBoundingBox 0x100ad0b0 (a CFrame ~CButton 0x100a3130 deleted)");
        int x = drawnX(), y = drawnY();
        r = {x, y, x + frameW(image), y + frameH(image)};
    }
    if (clip.x1 != clip.x0 && clip.y1 != clip.y0) {
        int px = drawnX(), py = drawnY();
        r = common(r, {clip.x0 + px, clip.y0 + py, clip.x1 + px, clip.y1 + py});
    }
    return r;
}

// CGraphicsObject::GetBoundingBox 0x1000553d on a CFrame: the file position, left/top clamped
gfx::Rect Animo::frameBox(int i) const {
    if (!data_ || i < 0 || i >= numImages()) return {};
    int x = imageX(i), y = imageY(i);
    return {std::max(0, x), std::max(0, y), x + frameW(i), y + frameH(i)};
}

gfx::Drawable* Animo::getFrame(const std::string& name) {
    int ne = numEvents();
    for (int e = 0; e < ne; e++) {
        int n = eventFrames(e);
        for (int i = 0; i < n; i++) {
            auto* r = frameRef(e, i);
            if (!r) continue;
            // CXString(char*) of a null name pointer is ""
            if (!script::equalsIgnoreCase(name, r->namePtr ? frameName(e, i) : std::string())) continue;
            // event +0x22[i], read into +0x228 with no bound
            const auto& ix = events()[e].imageIndex;
            int img = i < (int)ix.size() ? ix[i] : -1;
            if (img < 0 || img >= numImages()) {
                if (strictMode()) strictCrash("CAnimo::getFrame 0x100a8880 (image index outside +0x228)");
                return nullptr;
            }
            if ((int)frameObjs_.size() < numImages()) frameObjs_.resize(numImages());
            if (!frameObjs_[img]) frameObjs_[img] = std::make_unique<FrameObject>(*this, img);
            return frameObjs_[img].get();
        }
    }
    return nullptr;
}

void Animo::touchFrame(int img, const char* where) const {
    if (img >= 0 && img < (int)frameObjs_.size() && frameObjs_[img]) touchFreedGfx(frameObjs_[img].get(), where);
}

void Animo::touchFrames(const char* where) const {
    for (auto& f : frameObjs_)
        if (f) touchFreedGfx(f.get(), where);
}

// the frames go with CAnimo::Flush 0x100a7f40 (a load, the delete)
void Animo::dropFrameObjects() {
    touchFrames("CAnimo::Flush 0x100a7f40 (delete of a CFrame ~CButton 0x100a3130 deleted)");
    if (auto* en = eng())
        for (auto& f : frameObjs_)
            if (f) en->forgetDrawable(f.get());
    frameObjs_.clear();
}

gfx::Rect FrameObject::boundingBox() const {
    gfx::Rect r = a_.frameBox(img_);
    if (clip_.x1 != clip_.x0 && clip_.y1 != clip_.y0) {
        // the clip moved by GetPosition (CFrame 0x10007158: +0x164, the image's position here)
        int px = a_.imageX(img_), py = a_.imageY(img_);
        r = common(r, {clip_.x0 + px, clip_.y0 + py, clip_.x1 + px, clip_.y1 + py});
    }
    return r;
}

gfx::Rect FrameObject::getRect() const {
    int x = a_.imageX(img_), y = a_.imageY(img_);
    return {x, y, x + a_.frameW(img_), y + a_.frameH(img_)};
}

void FrameObject::drawAt(gfx::Surface& dst, int x, int y) {
    const formats::Bitmap* b = a_.frameBitmap(img_);
    if (!b || b->w <= 0 || b->h <= 0) return;
    const gfx::Rect* c = (clip_.x1 != clip_.x0 && clip_.y1 != clip_.y0) ? &clip_ : nullptr;
    gfx::blit(dst, *b, x, y, opacity, c);
}

void FrameObject::draw(gfx::Surface& dst) { drawAt(dst, a_.imageX(img_), a_.imageY(img_)); }

bool FrameObject::hasAlpha() const {
    const formats::Bitmap* b = a_.frameBitmap(img_);
    return b && b->hasAlpha();
}

uint8_t FrameObject::alphaAt(int x, int y) const {
    return a_.frameAlpha(img_, x - a_.imageX(img_), y - a_.imageY(img_));
}

int FrameObject::gfxWidth() const { return a_.frameW(img_); }
int FrameObject::gfxHeight() const { return a_.frameH(img_); }

// CAnimo::isInside 0x100014c4 -> CGraphicsObject::isInside 0x100bb830 on the current frame:
// the frame's own rect, no global position. a frame without alpha is taken as opaque (the
// dll reads through a null pointer)
bool Animo::isInside(int x, int y, bool alpha) const {
    if (image == -1) return false;
    gfx::Rect r = frameBox(image);
    if (!r.contains(x, y)) return false;
    if (!alpha) return true;
    const formats::Bitmap* b = frameBitmap(image);
    if (!b || !b->hasAlpha()) {
        if (strictMode()) strictCrash("CGraphicsObject::isInside 0x100bb830 (no alpha)");
        return true;
    }
    size_t i = (size_t)(y - r.y0) * b->w + (x - r.x0);
    return i < b->alpha.size() && b->alpha[i] != 0;
}

// CAnimo6::isAt 0x10004665 -> CGraphicsObject::isAt 0x10001023: the point minus GetPosition
// against the frame's own rect, alpha through ClientCoords and GetPixel(alpha)
// riwc 0x1000d770: the point goes to the frame unchanged (no GetPosition, vt 0xd8)
bool Animo::isAt(int x, int y, bool alpha) const {
    const bool abs = engine::game().animoIsAtAbsolute;
    int px = abs ? x : x - drawnX(), py = abs ? y : y - drawnY();
    if (image < 0 || image >= numImages()) return false;
    gfx::Rect r = frameBox(image);
    if (!r.contains(px, py)) return false;
    if (!alpha) return true;
    // the frame's ClientCoords (CGraphicsObject 0x10003125: minus +0x7c/+0x80) and GetPixel(-1)
    return frameAlpha(image, px - imageX(image), py - imageY(image)) != 0;
}

// CGraphicsObject::isNear(CXRect, int) 0x100028dd: the common area in percent of the own
// bounding box, near when the argument is not above it
bool Animo::isNear(const gfx::Rect& other, int percent) const {
    gfx::Rect own = boundingBox();
    int area = (own.y1 - own.y0) * (own.x1 - own.x0);
    gfx::Rect c = common(own, other);
    int ca = (c.y1 - c.y0) * (c.x1 - c.x0);
    double ratio = (double)ca * 100.0 / (double)area;
    // fcompp: unordered (0/0) is not near
    // riwc 0x1002e39e: jz after test ah, 0x41 is not-above, true for an unordered compare
    if (engine::game().isNearNanTrue) return !((double)percent > ratio);
    return (double)percent <= ratio;
}

// CAnimo6::redraw 0x100af330: the frame at +0x7c/+0x80 plus the global offset, the clipping
// rect handed to the frame
void Animo::draw(gfx::Surface& dst) {
    touchFrame(image, "CAnimo6::redraw 0x100af330 (the current CFrame ~CButton 0x100a3130 deleted)");
    const formats::Bitmap* b = imageBitmap(image);
    if (!b) return;
    // CAnimo6::redraw 0x100af330 ends with +0x22c = the frame object it drew, and +0x44 / +0xb0
    // are that frame's
    drawnImage_ = image;
    setData44Frame(image);
    // and the frame object keeps the SetOpacity it was given
    if (image < (int)frameObjs_.size() && frameObjs_[image]) frameObjs_[image]->opacity = opacity;
    const gfx::Rect* c = (clip.x1 != clip.x0 && clip.y1 != clip.y0) ? &clip : nullptr;
    int moveX = 0, moveY = 0;
    if (engine::game().turnFrame && !plainCAnimo) {
        // CGraphicsObject::redraw 0x100be600 (RiKN): a frame not turned yet goes through turnFrameRikn on the
        // animo's angle and scale, a turned one stays as it is. the draw that turns it also has the
        // clipping rect replaced by the whole new size (0x100be8a1), the Move is for that draw only
        auto it = own_->rotated.find(image);
        if (it == own_->rotated.end() && !b->px.empty()) {
            formats::Bitmap out;
            if (engine::game().turnFrame(*b, rotAngle_, rotSx_, rotSy_, out, moveX, moveY)) {
                it = own_->rotated.emplace(image, std::move(out)).first;
                c = nullptr;
            }
        }
        if (it != own_->rotated.end()) b = &it->second;
    }
    if (b->w > 0 && b->h > 0) gfx::blit(dst, *b, px_ + gx_ + moveX, py_ + gy_ + moveY, opacity, c);
}

void Animo::drawAt(gfx::Surface& dst, int x, int y) {
    int ox = gx_, oy = gy_;
    gx_ = x - anchorX;
    gy_ = y - anchorY;
    draw(dst);
    gx_ = ox;
    gy_ = oy;
}

// PASTE N 0x1004cce0 / W 0x1004d160 on a CAnimo: getPosition 0x10017d60 (+0x230, +0x234),
// setPosition 0x100145d0 -> SetGlobalPosition 0x100a83c0 (the point minus the anchor, the
// inspector told while +0x140), the redraw, then setPosition 0x100145a0 of the saved point
// through SetGlobalPosition again: the anchor comes off a second time
void Animo::pasteInto(gfx::Surface& dst, int x, int y) {
    int sx = gx_, sy = gy_;
    setGlobalPosition(x, y);
    draw(dst);
    setGlobalPosition(sx, sy);
}

bool Animo::hasAlpha() const {
    const formats::Bitmap* b = frameBitmap(image);
    return b && b->hasAlpha();
}

void Animo::alphaRow(int x, int y, int n, uint8_t* out) const {
    const formats::Bitmap* b = currentBitmap();
    if (!b || !b->hasAlpha()) {
        std::memset(out, 0xff, (size_t)n);
        return;
    }
    int lx = x - (px_ + gx_), ly = y - (py_ + gy_);
    if (ly < 0 || ly >= b->h) {
        std::memset(out, 0, (size_t)n);
        return;
    }
    const uint8_t* row = b->alpha.data() + (size_t)ly * b->w;
    for (int i = 0; i < n; i++) out[i] = lx + i >= 0 && lx + i < b->w ? row[lx + i] : 0;
}

// CGraphicsObject::GetPixel(channel -1, point) N 0x100020cc (body 0x100b95d0, W 0x100b9fe0) on frame
// object img, the point local to it: index x + Width (+0x38) * y; above +0xa0 (the alpha size) 0,
// else +0xb0[index], which reads before the plane for a negative index, one past it at the size
// and through null without a plane
uint8_t Animo::frameAlpha(int img, int lx, int ly) const {
    const formats::Bitmap* b = frameBitmap(img);
    if (!b) {
        if (strictMode()) strictCrash("CAnimo::GetPixel 0x100ab6a0 (no frame object)");
        return 0;
    }
    long long idx = (long long)frameW(img) * ly + lx;
    long long size = b->hasAlpha() ? (long long)b->alpha.size()
                                   : (data_ && img < (int)data_->file.images.size() ? data_->file.images[(size_t)img].extra[3] : 0);
    // risp 0x10020cc0 returns the channel's own low byte past the size (no 0 kept for it): 0xff for -1
    if (idx > size) return engine::game().gfxPixelPastIsChannel ? 0xff : 0;
    if (!b->hasAlpha()) {
        // through the null plane; the guard takes the frame as opaque
        if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x100020cc (no alpha)");
        return 0xff;
    }
    if (idx < 0 || idx >= (long long)b->alpha.size()) {
        if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x100020cc (outside the alpha plane)");
        return 0;
    }
    return b->alpha[(size_t)idx];
}

// CAnimo6::ClientCoords N 0x10003675 (the point minus +0x230/+0x234 and +0x7c/+0x80), then
// CAnimo::GetPixel N 0x100ab6a0 / W 0x100abe70 (vtable 0x88): the frame object the last redraw
// drew (+0x22c, CAnimo6::redraw 0x100af330) when there is one, else the current one (+0x214).
// getGraphicsAt 0x10004624 and the hot spots read it this way
// risp has no CAnimo::GetPixel and no drawn frame (CAnimo6::Redraw 0x1000b120 keeps none): getGraphicsAt 0x1004d640
// calls CGraphicsObject::GetPixel 0x10020cc0 on the animo itself, whose buffers CAnimo::Set 0x1000a600 copied from
// the current frame (+0xa0..+0xbc), after CAnimo6::ClientCoords 0x1000b3f0 (minus +0x260 / +0x264 and +0x94 / +0x98)
// risp / riu (GameProfile::annRleAlpha): neither has a CAnimo::GetPixel; getGraphicsAt (risp 0x1004d640, riu
// 0x1008c640) and CHotSpot::TestHit (risp 0x100233a0, riu 0x10028070) call CGraphicsObject::GetPixel on the animo
// itself, so the current frame's buffers as Set copied them (pikPixelAlpha). strict mode's only:
// the default keeps the decoded plane of the frame below
uint8_t Animo::alphaAt(int x, int y) const {
    if (engine::game().annRleAlpha && strictMode()) {
        if (image < 0 || image >= numImages()) {
            if (strictMode()) strictCrash("CGraphicsObject::GetPixel 0x10024d70 (no current frame)");
            return 0xff;
        }
        touchFrame(image, "CGraphicsObject::GetPixel 0x10024d70 (a CFrame deleted)");
        return pikPixelAlpha(x - (px_ + gx_), y - (py_ + gy_));
    }
    int img = drawnImage_ >= 0 && !engine::game().animoAlphaCurrentFrame ? drawnImage_ : image;
    if (img < 0 || img >= numImages()) {
        // +0x228[-1]
        if (strictMode()) strictCrash("CAnimo::GetPixel 0x100ab6a0 (no current frame)");
        return 0xff;
    }
    touchFrame(img, "CAnimo::GetPixel 0x100ab6a0 (a CFrame ~CButton 0x100a3130 deleted)");
    return frameAlpha(img, x - (px_ + gx_), y - (py_ + gy_));
}

namespace {
// CRLECompression::__decompresschar (risp 0x10015060, riu 0x10016630): new[n * 10], then a code, its run or its
// literal bytes, while fewer than n bytes are written; nothing bounds the input. `past`: it read past `inLen`
void dllDecompressChar(Animo::PikRle& d) {
    d.out.clear();
    d.past = false;
    const uint8_t* in = d.src;
    size_t i = 0;
    const long long n = d.n;
    do {
        if (i >= d.inLen) {
            d.past = true;
            break;
        }
        uint8_t c = in[i++];
        if ((c & 0x80) == 0) {
            for (unsigned k = c; k != 0; k--) {
                if (i >= d.inLen) {
                    d.past = true;
                    return;
                }
                d.out.push_back(in[i++]);
            }
        } else {
            if (i >= d.inLen) {
                d.past = true;
                break;
            }
            uint8_t v = in[i++];
            for (unsigned k = c & 0x7f; k != 0; k--) d.out.push_back(v);
        }
    } while ((long long)d.out.size() < n);
}
}

// CGraphicsObject::GetPixel(_channel -1, CXPoint) of risp 0x10020cc0 / riu 0x10024d70 on the animo: the index is
// x + Width (risp +0x48, riu +0x28) * y. the animo's own compression (risp +0xd4, riu +0xb4: frame 0's from its
// header, CAnimo::Load3 risp 0x10009650 / riu 0x100089d0 before riu's DeCompress) 4: the copied alpha pointer goes
// through __decompresschar(it, +0xac / +0x8c, w * h) for this read, +0xac / +0x8c = w * h (left so); anything else
// reads it as it is. then an index above +0xac / +0x8c gives the default (risp: the channel's byte, 0xff; riu 0),
// the byte at the index otherwise. the copied pointer is the frame's (gfxAlphaBytes): risp's always its packed
// stream for a frame of compression 4 (all its frames have frame 0's), so the decode gives the plane; riu's the
// decoded plane when the frame was the drawn one at the Set (rleViewDecoded_), which the decode then reads as a
// stream. riu's frames of compression 2 were decoded by CGraphicsObject::DeCompress 0x10025d30, which leaves +0x8c
// at the lzo size: the bound
uint8_t Animo::pikPixelAlpha(int lx, int ly) const {
    const bool risp = engine::game().gfxPixelPastIsChannel;
    const char* fnPixel = risp ? "CGraphicsObject::GetPixel 0x10020cc0" : "CGraphicsObject::GetPixel 0x10024d70";
    const uint8_t pastValue = risp ? 0xff : 0;
    const formats::Bitmap* b = frameBitmap(image);
    if (!b) {
        if (strictMode()) strictCrash((std::string(fnPixel) + " (no frame object)").c_str());
        return 0;
    }
    size_t n = 0;
    const uint8_t* v = gfxAlphaBytes(n);
    const long long idx = (long long)w_ * ly + lx;
    const long long wh = (long long)w_ * h_;
    const formats::AnnImage* im = data_ && image < (int)data_->file.images.size() ? &data_->file.images[(size_t)image] : nullptr;
    const bool own = own_ && ((image < (int)own_->images.size() && own_->images[image]) || own_->rotated.count(image));
    if (packState() == formats::CompRle) {
        if (!v) {
            // __decompresschar of a null pointer
            if (strictMode()) strictCrash(risp ? "CRLECompression::__decompresschar 0x10015060 (no alpha)" : "CRLECompression::__decompresschar 0x10016630 (no alpha)");
            return 0xff;
        }
        if (pikRle_.src != v || pikRle_.inLen != n || pikRle_.n != wh) {
            pikRle_.src = v;
            pikRle_.inLen = n;
            pikRle_.n = wh;
            dllDecompressChar(pikRle_);
        }
        // the input past its block reads the heap (no fault in the original): what was not written is 0 here, as a
        // byte the decode left unwritten in its new[n * 10]
        if (idx > wh) return pastValue;
        if (idx < 0 || idx >= (long long)pikRle_.out.size()) return 0;
        return pikRle_.out[(size_t)idx];
    }
    long long size = (long long)n;
    if (im && !own && !rleViewDecoded_) {
        if (formats::annKeepsRle(*im)) {
            // a packed frame in an animo of another compression: no shipped file has one, and its +0x8c after a
            // draw (riu's DeCompressRLE2 sets w * h, bringBackCompressed leaves it) is not followed here
            if (strictMode()) strictCrash((std::string(fnPixel) + " (an rle frame in an animo of another compression)").c_str());
            size = im->extraCount >= 4 ? (int32_t)im->extra[3] : 0;
        } else if (engine::game().animoRleDrawnDecoded && im->packed.compression == formats::CompLzo && b->hasAlpha())
            size = im->extraCount >= 4 ? (int32_t)im->extra[3] : 0;
    }
    if (idx > size) return pastValue;
    if (!v) {
        if (strictMode()) strictCrash((std::string(fnPixel) + " (no alpha)").c_str());
        return 0xff;
    }
    if (idx < 0 || idx >= (long long)n) {
        if (strictMode()) strictCrash((std::string(fnPixel) + " (outside the alpha plane)").c_str());
        return 0;
    }
    return v[(size_t)idx];
}

// CMC_Animo::getSignalEvent 0x10005b78: a trailing _REVERSE is dropped
static std::string signalEvent(const std::string& upperName) {
    // riu has no getSignalEvent: the handlers use the name as it is
    if (engine::game().animoNoSignalEvent) return upperName;
    static const std::string rev = "_REVERSE";
    if (upperName.size() > rev.size() && upperName.compare(upperName.size() - rev.size(), rev.size(), rev) == 0)
        return upperName.substr(0, upperName.size() - rev.size());
    return upperName;
}

// CPlayable::notify -> CMC_Animo::onPlayableStarted 0x1000210d, onPlayableTick 0x100019a1,
// onPlayableFinished 0x10002725: the most specific handler wins, then the plain signal
void Animo::notify(int code) {
    // CPlayable::notify (N 0x100ddbf0, W 0x100ddc70, WC 0x100ccf60, C 0x100c4080): the notifier list is cloned
    // (+0x80 vt 0x18, CXArray::clone WC 0x100eb250) and its count read once before anyone is told, so a notifier
    // added by a handler (a speaking node started from ONFINISHED: SeqSpeaking::play's addObserver) does not hear
    // this code. riu 0x10086a00 and risp 0x10047c10 walk the live list, the count read again after each call: the
    // other observers are taken after the CMC_Animo handlers there
    bool live = engine::game().playableNotifyLive;
    std::vector<std::pair<const void*, std::function<void(int)>>> obs;
    if (!live) obs = observers_;
    // every CMC_Animo observer in turn, each reading its own +0x58
    auto cmcs = cmcObs_;
    for (Animo* c : cmcs)
        if (std::find(cmcObs_.begin(), cmcObs_.end(), c) != cmcObs_.end()) c->notifyScript(code);
    // a snapshot: observers may detach while being told
    if (live) obs = observers_;
    for (auto& o : obs)
        if (o.first) o.second(code);
    observers_.erase(std::remove_if(observers_.begin(), observers_.end(), [](auto& o) { return !o.first; }),
                     observers_.end());
}

// each raises its signals only while the object's flag of that list name is set
// (CMC_Object+0x34 [3] ONSTARTED, [4] ONFINISHED, [7] ONFRAMECHANGED): no handler, no signal
void Animo::notifyScript(int code) {
    // the player of +0x58, not the notifier
    const Animo& p = *player_;
    std::string evName = signalEvent(upper(p.eventName(p.ev)));
    if (code == 1) {
        if (!signalFlag("ONSTARTED")) return;
        if (!onSignal("ONSTARTED^" + evName)) onSignal("ONSTARTED");
    } else if (code == 3) {
        if (!signalFlag("ONFINISHED")) return;
        if (!onSignal("ONFINISHED^" + evName)) onSignal("ONFINISHED");
    } else if (code == 2) {
        if (!signalFlag("ONFRAMECHANGED")) return;
        const formats::AnnFrameRef* r = p.frameRef(p.ev, p.frame);
        bool done;
        // 0x1002fce0: the named branch upper cases the event name, the FRAME^ branch does not
        std::string tickEv = evName;
        if (r && r->namePtr && engine::game().animoTickFrameName) {
            // risp 0x10025ee0: the frame's name after "onFrameChangedFrame^"
            done = onSignal("ONFRAMECHANGEDFRAME^" + upper(p.frameName(p.ev, p.frame)));
        } else if (r && r->namePtr) {
            done = onSignal("ONFRAMECHANGED^" + upper(p.frameName(p.ev, p.frame)));
        } else {
            done = onSignal("ONFRAMECHANGEDFRAME^" + std::to_string(p.image));
            // risp 0x10025ee0 takes the same GetEventName in both branches, its handler names compare without case
            if (!engine::game().animoTickFrameName) tickEv = signalEvent(p.eventName(p.ev));
        }
        if (!done && !onSignal("ONFRAMECHANGED^" + tickEv)) onSignal("ONFRAMECHANGED");
    }
}

// ---- the animo as a button (CMC_Animo as CMouseListener) --------------------

// CMC_Object +0x34: set once a handler of the signal (or of one of its ^ variants) exists
// the +0x34 flag of that list name, as onMouseMove 0x10001d52 / onClick 0x100058c1 / onRelease
// 0x10003869 / onCollision 0x100077f2 test it (set by addBehaviour, kept by removeBehaviour)
bool Animo::anyHandler(const std::string& base) const { return signalFlag(base); }

// CMC_Animo::verifyBehaviour 0x1002ddc0: the first ONCLICK*, ONRELEASE*, ONFOCUSON or
// ONFOCUSOFF handler registers the animo with the window (registerMouseListener, PRIORITY)
void Animo::verifyHandlers() {
    if (listening) return;
    // risp's CMC_Animo is no CMouseListener (its vtables 0x10071bf8 / 0x10071c00 / 0x10071c0c: CCollisionObserver,
    // CPlayableObserver, CMC_Object) and has no verifyBehaviour: ONCLICK and the other mouse signals are never raised
    if (engine::game().animoNoMouse) return;
    for (auto& [sig, hs] : handlers_) {
        if (hs.empty()) continue;
        if (script::startsWith(sig, "ONCLICK") || script::startsWith(sig, "ONRELEASE") || sig == "ONFOCUSON" ||
            sig == "ONFOCUSOFF") {
            focused = false;
            listening = true;
            // the priority is CMC_Animo+0x5c, the PRIORITY property (riu +0x4c, its ctor 0x1002bfe0): kn 0x1002ddc0,
            // wa 0x1002e110, wc 0x10039370, c8 0x10033ec0, riu 0x1002cb40. the window's sorted vector then walks
            // the higher priorities first (riu S21_0_WARSZTAT: ANIMOPROJEKT 600 before PRALKA / PIECYK 250)
            if (auto* en = eng()) en->input().addMouseListener(this, priority);
            return;
        }
    }
}

// CAnimo6::isPlaying(char*) 0x10003f17: playing and the current event named exactly so
bool Animo::isPlayingEvent(const char* name) const {
    const Animo& p = *player_;
    if (p.state != 0) return false;
    auto* E = p.event(p.ev);
    return E && E->name == name;
}

// ONFIRSTFRAME: the first image's own rect (GetFrame(getFirstFrame() = 0)), else GetBoundingBox
gfx::Rect Animo::buttonBox() const { return onFirstFrame ? player_->frameBox(0) : player_->boundingBox(); }

// CMC_Animo::onFoncusOn 0x1002eed0: +0x62, not while ONCLICK plays, then BeginActiveCursor
// when +0x64 (SETASBUTTON's second argument) is set
void Animo::onFocusOn() {
    if (!asButton) return;
    if (isPlayingEvent("ONCLICK")) return;
    player_->play("ONFOCUSON", 0);
    touchOpen = true;
    if (activeCursor)
        if (auto* en = eng()) en->input().beginActiveCursor();
}

// onFocusOff 0x1002ef40: EndActiveCursor with +0x64 whether or not ONFOCUSOFF was played
void Animo::onFocusOff() {
    if (!isPlayingEvent("ONCLICK")) {
        player_->play("ONFOCUSOFF", 0);
        touchOpen = false;
    }
    if (activeCursor)
        if (auto* en = eng()) en->input().endActiveCursor();
}

static const char* mouseButton(int b) { return b == 0 ? "LEFT" : b == 1 ? "MIDDLE" : b == 2 ? "RIGHT" : ""; }

// CMC_Animo::onMouseMove 0x10001d52: plays ONFOCUSON/ONFOCUSOFF on the way in and out, the
// signals only with a handler (the focus flag is not kept without one), never consumes
bool Animo::onMouseMove(int x, int y) {
    auto* en = eng();
    // CPlayable::isVisible (CPlayable+0x58) stays true for an animo
    if (!asButton || (en && engine::rvec::windowPaused(en->scenePaused()))) return false;
    gfx::Rect r = buttonBox();
    bool send = listening && (anyHandler("ONFOCUSON") || anyHandler("ONFOCUSOFF"));
    if (!focused) {
        if (!r.contains(x, y)) return false;
        onFocusOn();
        if (!send) return false;
        focused = true;
        onSignal("ONFOCUSON");
    } else {
        if (r.contains(x, y)) return false;
        onFocusOff();
        if (!send) return false;
        focused = false;
        onSignal("ONFOCUSOFF");
    }
    return false;
}

// CMC_Animo::onClick 0x100058c1 + onClick() 0x100032b0
bool Animo::onClick(int button, int x, int y) {
    auto* en = eng();
    if (!asButton || (en && engine::rvec::windowPaused(en->scenePaused())) || !listening) return false;
    if (!buttonBox().contains(x, y)) return false;
    // onClick() 0x1002efb0: ONCLICK unless already playing, EndActiveCursor with +0x64
    if (!isPlayingEvent("ONCLICK")) player_->play("ONCLICK", 0);
    touchOpen = false;
    if (activeCursor && en) en->input().endActiveCursor();
    if (anyHandler("ONCLICK"))
        if (!onSignal(std::string("ONCLICK^") + mouseButton(button))) onSignal("ONCLICK");
    return true;
}

// onClick's own tests, nothing done
bool Animo::takesClickAt(int x, int y) const {
    auto* en = eng();
    if (!asButton || (en && engine::rvec::windowPaused(en->scenePaused())) || !listening) return false;
    return buttonBox().contains(x, y);
}

// ONFOCUSON played as onFocusOn plays it, also while ONCLICK still runs (a quick tap after the one that hid it)
void Animo::touchShow() {
    player_->play("ONFOCUSON", 0);
    touchOpen = true;
}

// CMC_Animo::onRelease 0x10003869
bool Animo::onRelease(int button, int x, int y) {
    auto* en = eng();
    if (!asButton || (en && engine::rvec::windowPaused(en->scenePaused())) || !listening || !anyHandler("ONRELEASE")) return false;
    if (!buttonBox().contains(x, y)) return false;
    if (!onSignal(std::string("ONRELEASE^") + mouseButton(button))) onSignal("ONRELEASE");
    // riwc 0x1003adb0: every path ends in the CMouseListener stub 0x10004040 (xor al, al)
    return !engine::game().animoReleaseFalse;
}

// ---- PLAYRAND: CUnit6::addRandomPlayable 0x10028970 / CRandomPlayable ----------

namespace {
// CRandomPlayable 0x100040b1: one list per scene unit (CUnit6+0x88, Engine::randomPlayable here),
// ticked by a 1 s window timer
struct RandomPlayable {
    std::vector<std::pair<Animo*, Animo::RandomEntry*>> entries;
    bool unit = false;  // made by CUnit6::initialize (else by the first PLAYRAND without a unit)
    // +0x20, the notifier list. the port's one notifier (the unit) is called straight from
    // notify, so nothing adds here. CRandomPlayable::removeNotifier N 0x100de990 / W 0x100dea10:
    // +0x20's remove (vt 0x40, the first match). unreachable in RiKN/RiKwA: no reference but the
    // export table
    std::vector<const void*> notifiers;
    void removeNotifier(const void* n) {
        auto it = std::find(notifiers.begin(), notifiers.end(), n);
        if (it != notifiers.end()) notifiers.erase(it);
    }
};

RandomPlayable* randomPlayable(engine::Engine* en) { return static_cast<RandomPlayable*>(en->randomPlayable.get()); }

// CRandomPlayable ctor 0x100040b1: CXTimer::add(this, 1000); onTimer 0x10005d49: every entry ticks
RandomPlayable* makeRandomPlayable(engine::Engine* en, bool unit) {
    auto rp = std::make_shared<RandomPlayable>();
    rp->unit = unit;
    en->randomPlayable = rp;
    en->timers().add(rp.get(), 1000, [en]() {
        RandomPlayable* r = randomPlayable(en);
        if (!r) return;
        auto list = r->entries;
        for (auto& [a, e] : list) {
            RandomPlayable* cur = randomPlayable(en);
            if (!cur) return;
            if (std::find(cur->entries.begin(), cur->entries.end(), std::make_pair(a, e)) == cur->entries.end()) continue;
            a->randomTick(*e);
        }
    });
    return rp.get();
}
}

// CUnit6::initialize 0x100011cc: the unit's CRandomPlayable, its 1 s timer from now
void startRandomPlayable(engine::Engine& en) {
    stopRandomPlayable(en);
    makeRandomPlayable(&en, true);
}

size_t randomPlayableEntries(engine::Engine& en) {
    RandomPlayable* rp = randomPlayable(&en);
    return rp ? rp->entries.size() : 0;
}

RandomPlayableView randomPlayableView(engine::Engine& en) {
    RandomPlayableView v;
    if (RandomPlayable* rp = randomPlayable(&en)) {
        v.exists = true;
        v.unit = rp->unit;
        v.entries = rp->entries;
    }
    return v;
}

// CUnit6::done 0x10003a8a deletes it (~CRandomPlayable 0x10005290: timer removed, entries freed)
void stopRandomPlayable(engine::Engine& en) {
    RandomPlayable* rp = randomPlayable(&en);
    if (!rp) return;
    en.timers().remove(rp);
    en.randomPlayable.reset();
}

// CRandomPlayableEntry::initialize 0x100065e1: random(60 / per minute) + 1 seconds to wait,
// random(repeats - 1) plays in a row
void Animo::initRandom(RandomEntry& e) {
    double s = 60.0 / e.perMinute;
    // _ftol: out of range is the integer indefinite
    int n = (std::isfinite(s) && s > -2147483649.0 && s < 2147483648.0) ? (int)s : INT32_MIN;
    e.countdown = engine::random(n) + 1;
    e.target = engine::random(e.repeats - 1);
    e.played = 0;
}

// CRandomPlayableEntry ctor 0x100045d9 + CRandomPlayable::add 0x10003cdd
void Animo::addRandom(double perMinute, int repeats, const std::string& name) {
    auto* en = eng();
    if (!en) return;
    auto ent = std::make_unique<RandomEntry>();
    RandomEntry* p = ent.get();
    p->perMinute = perMinute;
    p->repeats = repeats;
    p->name = name;
    // CRandomPlayableEntry::onPlayableFinished 0x100030ad: CUnit6 is the only notifier and its
    // onRandomPlayableFinished says false, so: again next second until the run is played out
    addObserver(p, [this, p](int code) {
        if (code != 3) return;
        if (p->played < p->target) p->countdown = 1;
        else initRandom(*p);
    });
    initRandom(*p);
    random_.push_back(std::move(ent));
    RandomPlayable* rp = randomPlayable(en);
    if (!rp) {
        // without a scene unit (getDefUnit null) the dll calls through a null pointer
        if (strictMode()) strictCrash("CUnit6::addRandomPlayable 0x10028970 (no unit)");
        rp = makeRandomPlayable(en, false);
    }
    rp->entries.push_back({this, p});
}

// CRandomPlayableEntry::tick 0x1000538a
void Animo::randomTick(RandomEntry& e) {
    if (isPlaying()) return;
    e.countdown = (int)((uint32_t)e.countdown - 1u);
    if (e.countdown != 0) return;
    e.played++;
    // CRandomPlayable::notify(entry, true): CUnit6's onRandomPlayableStarted says true
    if (e.name.empty()) {
        // up to ten random events (rand() % +0x21c) until one plays (N 0x100dea80 / W 0x100deb00, W's
        // slots one later: vt 0x144 / 0x134). no events (a flushed animo: Flush 0x100a7f40 writes
        // +0x21c 0, the entry stays in the list) is `idiv` by zero (lst 0x100deadb): guard nothing
        int n = numEvents();
        if (n == 0) {
            if (strictMode()) strictCrash("CRandomPlayableEntry::tick 0x100dea80 (rand() % 0 events)");
            return;
        }
        for (int i = 0;;) {
            play(crtRand() % n, 0);
            if (++i >= 10) break;
            if (isPlaying()) return;
        }
    } else {
        // CPlayable::play(CXString) 0x10002ced: stop(false), the name kept as parameter, +0x1c 1, play()
        stop(false);
        pstatus = 1;
        playCurrent();
    }
}

// the entries leave with the animo (the dll keeps them until the scene unit goes)
void Animo::dropRandom() {
    if (random_.empty()) return;
    for (auto& r : random_) removeObserver(r.get());
    if (auto* en = eng())
        if (RandomPlayable* rp = randomPlayable(en)) {
            auto& v = rp->entries;
            v.erase(std::remove_if(v.begin(), v.end(), [this](auto& q) { return q.first == this; }), v.end());
            if (v.empty() && !rp->unit) {
                en->timers().remove(rp);
                en->randomPlayable.reset();
            }
        }
    random_.clear();
}

// ---- CMC_Animo_Runner -----------------------------------------------------

static bool isIntArg(const Value& v) { return v.type == VType::Int; }

// the names Animo::call takes itself (the rest go to Object::call)
static bool isAnimoMethod(const std::string& m) {
    static const std::set<std::string> names = {
        "ADDBEHAVIOUR", "CLEARCLIPPING", "DRAWONTO", "FLIPH", "FLIPV", "GETALPHA", "GETANCHOR", "GETCENTERX",
        "GETCENTERY", "GETCFRAMEINEVENT", "GETCURRFRAMEPOSX", "GETCURRFRAMEPOSY", "GETENDX", "GETENDY",
        "GETEVENTNAME", "GETEVENTNUMBER", "GETFPS", "GETFRAME", "GETFRAMENAME", "GETFRAMENO", "GETHEIGHT",
        "GETMAXHEIGHT", "GETMAXWIDTH", "GETNOE", "GETNOF", "GETNOFINEVENT", "GETOPACITY", "GETPIXEL",
        "GETPOSITIONX", "GETPOSITIONY", "GETPRIORITY", "GETWIDTH", "HIDE", "INVALIDATE", "ISAT", "ISINSIDE",
        "ISNEAR", "ISPLAYING", "ISVISIBLE", "LOAD", "MERGEALPHA", "MONITORCOLLISION", "MOVE", "NEXTFRAME", "NPLAY",
        "PAUSE", "PLAY", "PLAYRAND", "PLAYREVERSE", "PREVFRAME", "REMOVEMONITORCOLLISION", "REPLACECOLOR",
        "RESETFLIPS", "RESUME", "ROTATERZ", "SETANCHOR", "SETASBUTTON", "SETBACKWARD", "SETCLIPPING",
        "SETFORWARD", "SETFPS", "SETFRAME", "SETFRAMENAME", "SETFREQ", "SETONFF", "SETOPACITY", "SETPAN",
        "SETPOSITION", "SETPRIORITY", "SETVOLUME", "SHOW", "STOP"};
    return names.count(m) != 0;
}

// the runner methods that stay on the CMC_Animo when its +0x58 is another object's player
static bool isCmcMethod(const std::string& m) {
    return m == "PLAY" || m == "LOAD" || m == "SETASBUTTON" || m == "SETONFF" || m == "MONITORCOLLISION" ||
           m == "REMOVEMONITORCOLLISION" || m == "ADDBEHAVIOUR" || !isAnimoMethod(m);
}

// CMC_String::getValue 0x1008fb60 on a parameter of any type: the CXString copy 0x10005849 of
// +0x50, which reads the length at +0x54, the capacity at +0x58 and the text at +0x5c. a DOUBLE
// (0x60 bytes: value +0x50, default +0x58) gives the value's high dword as the length: above 0
// the text is the default's high dword as a pointer (null or wild, a crash), else "" in a
// malloc of the default's low dword (above 2 GB that fails and the terminator store crashes).
// a BOOL is 0x54 bytes, the rest is the heap's. false where the dll crashes or reads that
static bool stringField(const Value& v, std::string& out) {
    if (v.type == VType::Str) {
        out = v.s;
        return true;
    }
    if (v.type != VType::Dbl) return false;
    double def = v.d;
    if (auto* var = dynamic_cast<const Variable*>(v.var); var && var->def_.type == VType::Dbl) def = var->def_.d;
    uint64_t vb, db;
    std::memcpy(&vb, &v.d, 8);
    std::memcpy(&db, &def, 8);
    if ((int32_t)(uint32_t)(vb >> 32) > 0) return false;
    if ((uint32_t)db >= 0x80000000u) return false;
    out.clear();
    return true;
}

// the bitmap behind another graphics object (CGraphicsObject +0x44/+0xb0, +0x38/+0x3c)
static const formats::Bitmap* drawableBitmap(gfx::Drawable* d) {
    if (auto* a = dynamic_cast<Animo*>(d)) return a->currentBitmap();
    if (auto* i = dynamic_cast<Image*>(d)) return i->bitmap();
    return nullptr;
}

// what a CMC_Animo_Runner::run case (body N 0x10036060, the 71 cases read) reads through getAnimo
// (+0x58) when a ~CButton (0x100a3130) deleted that CAnimo (freedgfx.h). not listed, as they do
// not read it: SETPRIORITY 0x10004cfa / GETPRIORITY 0x10004728 (the canvas list by pointer),
// SETASBUTTON 0x10003143, SETONFF 0x1000485e (the CMC_Animo's own fields), LOAD 0x10004692
// (CMC_Animo::load reads the old one: checked there). MERGEALPHA and DRAWONTO read it only when the
// named object is found (checked there). ~CAnimo (0x10006636 / CAnimo6 0x10006a5a) takes it out
// of the CAnimationManager (remove 0x1000259f), so no tick reads it after the delete
static const FreedCase kFreedAnimoCases[] = {
    {"GETNOFINEVENT", "CMC_Animo_Runner::getNOFInEvent 0x100325c0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"INVALIDATE", "CMC_Animo_Runner::invalidate 0x10032360 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETCURRFRAMEPOSY", "CMC_Animo_Runner::getCurrFramePositionY 0x100323d0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"FLIPH", "CMC_Animo_Runner::flipH 0x100330c0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"ISVISIBLE", "CMC_Animo_Runner::isVisible 0x10032500 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETEVENTNAME", "CMC_Animo_Runner::getEventName 0x10031580 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETCLIPPING", "CMC_Animo_Runner::setClipping 0x100307c0 (the CAnimo ~CButton 0x100a3130 deleted)", 4, 1, 1},
    {"GETPOSITIONX", "CMC_Animo_Runner::getPositionX 0x10030e70 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETOPACITY", "CMC_Animo_Runner::getOpacity 0x10032890 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"RESETFLIPS", "CMC_Animo_Runner::resetFlip 0x10033140 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETPAN", "CMC_Animo_Runner::setPanning 0x10032950 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"GETPIXEL", "CMC_Animo_Runner::getPixel 0x10032010 (the CAnimo ~CButton 0x100a3130 deleted)", 2},
    {"GETCENTERY", "CMC_Animo_Runner::getCenterY 0x10032490 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETHEIGHT", "CMC_Animo_Runner::getHeight 0x10030f90 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"CLEARCLIPPING", "CMC_Animo_Runner::clearClipping 0x10030790 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETFRAME", "CMC_Animo_Runner::getFrame 0x10030fd0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETENDY", "CMC_Animo_Runner::getEndY 0x10033790 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETMAXWIDTH", "CMC_Animo_Runner::getMaxWidth 0x100326e0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETFPS", "CMC_Animo_Runner::getFPS 0x10032240 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"PLAYREVERSE", "CMC_Animo_Runner::playReverse 0x10033210 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SHOW", "CMC_Animo_Runner::show 0x10030550 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETOPACITY", "CMC_Animo_Runner::setOpacity 0x10032830 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"GETPOSITIONY", "CMC_Animo_Runner::getPositionY 0x10030ee0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETANCHOR", "CMC_Animo_Runner::getAnchor 0x10033440 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETCENTERX", "CMC_Animo_Runner::getCenterX 0x10032420 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETENDX", "CMC_Animo_Runner::getEndX 0x10033710 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETFRAMENAME", "CMC_Animo_Runner::getFrameName 0x10031010 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"MONITORCOLLISION", "CMC_Animo_Runner::monitorCollision 0x10031c40 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"GETWIDTH", "CMC_Animo_Runner::getWidth 0x10030f50 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"NPLAY", "CMC_Animo_Runner::nPlay 0x100332f0 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"REPLACECOLOR", "CMC_Animo_Runner::replaceColor 0x10033560 (the CAnimo ~CButton 0x100a3130 deleted)", 6},
    {"SETBACKWARD", "CMC_Animo_Runner::setBackward 0x10031d30 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"PAUSE", "CMC_Animo_Runner::pause 0x100305b0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"ISAT", "CMC_Animo_Runner::isAt 0x10033390 (the CAnimo ~CButton 0x100a3130 deleted)", 3},
    {"ISNEAR", "CMC_Animo_Runner::isNear 0x100317a0 (the CAnimo ~CButton 0x100a3130 deleted)", 5, 2, 2},
    {"MOVE", "CMC_Animo_Runner::move 0x100306b0 (the CAnimo ~CButton 0x100a3130 deleted)", 2},
    {"GETEVENTNUMBER", "CMC_Animo_Runner::getEventNumber 0x100316b0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"RESUME", "CMC_Animo_Runner::resume 0x100305e0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"NEXTFRAME", "CMC_Animo_Runner::nextFrame 0x10031d50 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"PREVFRAME", "CMC_Animo_Runner::prevFrame 0x10031d70 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETNOE", "CMC_Animo_Runner::getNOE 0x10032540 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETFREQ", "CMC_Animo_Runner::setFrequency 0x100329f0 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"SETFPS", "CMC_Animo_Runner::setFPS 0x100321e0 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"SETFRAME", "CMC_Animo_Runner::setFrame 0x10030a90 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETFRAMENAME", "CMC_Animo_Runner::setFrameName 0x10031220 (the CAnimo ~CButton 0x100a3130 deleted)", 2},
    {"REMOVEMONITORCOLLISION", "CMC_Animo_Runner::removeMonitorCollision 0x10031cd0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"PLAYRAND", "CMC_Animo_Runner::playRand 0x10031af0 (the CAnimo ~CButton 0x100a3130 deleted)", 4},
    {"HIDE", "CMC_Animo_Runner::hide 0x10030580 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"ISPLAYING", "CMC_Animo_Runner::isPlaying 0x10030c60 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETFORWARD", "CMC_Animo_Runner::setForward 0x10031d10 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETFRAMENO", "CMC_Animo_Runner::getFrameNo 0x100313c0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETALPHA", "CMC_Animo_Runner::getAlpha 0x10031df0 (the CAnimo ~CButton 0x100a3130 deleted)", 2},
    {"GETCFRAMEINEVENT", "CMC_Animo_Runner::getCFrameInEvent 0x10032760 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETANCHOR", "CMC_Animo_Runner::setAnchor 0x10032a50 (the CAnimo ~CButton 0x100a3130 deleted)", 2, 1, 0},
    {"GETCURRFRAMEPOSX", "CMC_Animo_Runner::getCurrFramePositionX 0x10032380 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"SETPOSITION", "CMC_Animo_Runner::setPosition 0x10030610 (the CAnimo ~CButton 0x100a3130 deleted)", 2},
    {"SETVOLUME", "CMC_Animo_Runner::setVolume 0x100328c0 (the CAnimo ~CButton 0x100a3130 deleted)", 1},
    {"GETNOF", "CMC_Animo_Runner::getNOF 0x10032580 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"STOP", "CMC_Animo_Runner::stop 0x10030be0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"ISINSIDE", "CMC_Animo_Runner::isInside 0x10031a20 (the CAnimo ~CButton 0x100a3130 deleted)", 3},
    {"FLIPV", "CMC_Animo_Runner::flipV 0x10033100 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"PLAY", "CMC_Animo_Runner::play 0x100309d0 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
    {"GETMAXHEIGHT", "CMC_Animo_Runner::getMaxHeight 0x10032720 (the CAnimo ~CButton 0x100a3130 deleted)", 0},
};

Value Animo::call(script::Ctx& ctx, const std::string& m, script::Args& a) { return callImpl(ctx, m, a, true); }

// a missing argument crashes the original (getParameter reads past the vector), here 0/""
static bool missing(const script::Args& a, size_t i) {
    if (i >= a.size() && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540");
    return i >= a.size();
}
static int argInt(const script::Args& a, size_t i) { return missing(a, i) ? 0 : a[i].toInt(); }
static std::string argStr(const script::Args& a, size_t i) { return missing(a, i) ? std::string() : a[i].toStr(); }
static bool argBool(const script::Args& a, size_t i) { return !missing(a, i) && a[i].toBool(); }

// forward false: the call reached this object as the player of another ANIMO's +0x58
Value Animo::callImpl(script::Ctx& ctx, const std::string& m, script::Args& a, bool forward) {
    auto* en = eng();
    Container* cont = ctx.cont ? ctx.cont : container_;
    // the runner works on getAnimo (+0x58): with another ANIMO's player there, the CAnimo calls
    // go to it, the CMC_Animo ones (LOAD, behaviours, the button, the collision observer) stay
    // a CAnimo a ~CButton deleted: the case's first read through getAnimo
    if (forward && hasPlayer_ && isAnimoMethod(m)) touchFreedCase(player_, kFreedAnimoCases, m, a.size());
    if (forward && player_ != this && !isCmcMethod(m)) return player_->callImpl(ctx, m, a, false);
    // riu's CMC_Animo_Runner where it differs (objects/animo_riu_risp.cpp)
    if (auto own = engine::game().animoRunner)
        if (Value r; own(*this, ctx, m, a, r)) return r;
    if (auto over = engine::game().runnerOverride)
        if (Value r; over(*this, ctx, m, a, r)) return r;
    if (m == "ROTATERZ" && engine::game().animoRotateRZ) {
        // CMC_Animo_Runner::rotateRZ, the double argument goes to the frame's rotateRZ, unused
        if (a.empty() && strictMode()) strictCrash("CMC_Runner::getParameter (ROTATERZ)");
        engine::game().animoRotateRZ(px_, py_, baseX_, baseY_);
        return {};
    }
    if (m == "PLAY") {
        // play 0x10007635: with an argument the CMC_Animo observer is added again first
        // (addNotifier, a player from LOAD off the canvas has none), then Play(name, 0, 15)
        if (a.empty()) player_->playCurrent();
        else {
            // ric 0x10037e60 has no addNotifier there: the CMC_Animo hears the player only through the
            // observer its load and ctor set
            if (!engine::game().animoPlayNoNotifier) player_->addCmcObserver(this);
            player_->play(a[0].toStr(), 0);
        }
        return {};
    }
    if (m == "STOP") {
        // stop 0x100072d9
        stop(a.empty() ? true : a[0].toBool());
        return {};
    }
    // pause 0x10004750 / resume 0x100051eb -> CAnimo::Pause / Resume
    if (m == "PAUSE") return pause(), Value{};
    if (m == "RESUME") return resume(), Value{};
    // show 0x100033a5 -> CAnimo6::show, hide 0x10005eac -> CAnimo6::hide
    if (m == "SHOW") return show(), Value{};
    if (m == "HIDE") return hide(), Value{};
    if (m == "SETFRAME") {
        // setFrame 0x10005777
        if (a.size() == 2) {
            // 0x10030a90: both raw, type 1 an int, anything else CMC_String::getValue (stringField)
            // getParameter 0 then 1, each once (rikn 0x10030abb / 0x10030ac9, riwc 0x1003cc78 / 0x1003cc84, ric
            // 0x10037ef8 / 0x10037f04)
            const Value p0 = a[0], p1 = a[1];
            std::string s0, s1;
            bool ok0 = isIntArg(p0) || stringField(p0, s0);
            bool ok1 = isIntArg(p1) || stringField(p1, s1);
            if (!ok0 || !ok1) {
                if (strictMode()) strictCrash("CMC_String::getValue 0x1008fb60 (SETFRAME on a DOUBLE or BOOL)");
                return {};
            }
            int e = isIntArg(p0) ? p0.i : eventNo(s0);
            if (isIntArg(p1)) setEventFrame(e, p1.i);
            else setEventFrame(e, s1);
        } else {
            setFrame(a.empty() ? 0 : a[0].toInt());
        }
        return {};
    }
    if (m == "SETFRAMENAME") {
        // setFrameName 0x10005821: (event int or name via getFrameNo, frame int, name), the
        // name is strcpy'd over the frame's own (the dll overruns it when longer)
        // getParameter 0 once (0x10031242, riwc 0x1003d2df, ric 0x1003855f), then getParameterInteger 1 and
        // getParameterString 2
        const Value p0 = missing(a, 0) ? Value{} : a[0].get();
        int e = missing(a, 0) ? 0 : (isIntArg(p0) ? p0.i : eventNo(p0.toStr()));
        if (e == -1) e = ev;
        int fr = argInt(a, 1);
        std::string name = argStr(a, 2);
        if (e < 0 || e >= numEvents() || fr < 0 || fr >= (int)events()[e].frames.size()) {
            // +0x1e0[event][frame] unchecked: a bad index writes through garbage
            if (strictMode()) strictCrash("CMC_Animo_Runner::setFrameName 0x10031220");
            return {};
        }
        if (!events()[e].frames[fr].namePtr) {
            // 0x10031220 copies into *frame, a frame without a name is a null pointer
            if (strictMode()) strictCrash("CMC_Animo_Runner::setFrameName 0x10031220 (frame without a name)");
            return {};
        }
        own_->names[nameKey(e, fr)] = name;
        return {};
    }
    if (m == "NEXTFRAME") return next(), Value{};
    if (m == "PREVFRAME") return prev(), Value{};
    if (m == "SETPOSITION") {
        // setPosition 0x10006efb -> CAnimo::setPosition -> SetGlobalPosition (anchor subtracted)
        // getParameterInteger 0, then 1 (rikn 0x1003062f / 0x1003063d, riwc 0x1003c91c / 0x1003c928, ric
        // 0x10037bbc / 0x10037bc8, riu 0x1002efcc / 0x1002efd8)
        const int x = argInt(a, 0);
        const int y = argInt(a, 1);
        // risp's CMC_Animo_Runner::run 0x100266e0 "setPosition" / riu's setPosition 0x1002efb0: Invalidate (vt 0x8c
        // / 0x94), setPosition (vt 0x24 / 0x28), Invalidate again: the old and the new box, two regions
        const bool rr = gfx::regionDll() != 0;
        if (rr) gfx::Canvas::gfxInvalidate(*this);
        setGlobalPosition(x, y);
        if (rr) gfx::Canvas::gfxInvalidate(*this);
        return {};
    }
    if (m == "MOVE") {
        // move 0x1000500b -> CAnimo::Move
        // getParameterInteger 0, then 1 (rikn 0x100306cf / 0x100306dd, riwc 0x1003c99c / 0x1003c9a8, ric
        // 0x10037c3c / 0x10037c48, riu 0x1002f04c / 0x1002f058)
        const int dx = argInt(a, 0);
        const int dy = argInt(a, 1);
        move(dx, dy);
        return {};
    }
    if (m == "GETPOSITIONX") return Value::ofInt(a.empty() ? drawnX() : gx_);
    if (m == "GETPOSITIONY") return Value::ofInt(a.empty() ? drawnY() : gy_);
    if (m == "GETCURRFRAMEPOSX" || m == "GETCURRFRAMEPOSY") {
        // getCurrFramePosition 0x100071e9: the frame image's own position
        if (image == -1) return Value::ofInt(0);
        return Value::ofInt(m == "GETCURRFRAMEPOSX" ? imageX(image) : imageY(image));
    }
    if (m == "GETWIDTH") return Value::ofInt(w_);
    if (m == "GETHEIGHT") return Value::ofInt(h_);
    if (m == "GETCENTERX") return Value::ofInt(drawnX() + w_ / 2);
    if (m == "GETCENTERY") return Value::ofInt(drawnY() + h_ / 2);
    if (m == "GETENDX") return Value::ofInt((a.empty() ? drawnX() : gx_) + w_);
    if (m == "GETENDY") return Value::ofInt((a.empty() ? drawnY() : gy_) + h_);
    // getFrame 0x1000287e -> CAnimo::Current, the image index
    if (m == "GETFRAME") return Value::ofInt(image);
    if (m == "GETCFRAMEINEVENT") return Value::ofInt(frame);
    if (m == "GETNOE") return Value::ofInt(numEvents());
    // getNOF 0x10007261 -> CAnimo::GetNOF, the number of images
    if (m == "GETNOF") return Value::ofInt(numImages());
    if (m == "GETNOFINEVENT") {
        if (a.empty()) return Value::ofInt(0);
        // getParameter 0 once (rikn 0x10032613, riwc 0x1003e237, ric 0x100394b7)
        const Value p0 = a[0];
        if (isIntArg(p0)) {
            // GetNOFInEvent(int) 0x10004c78 indexes +0x1dc unchecked: garbage past the end, 0 here
            int n = p0.i;
            if ((n < -1 || n >= numEvents()) && strictMode()) strictCrash("CAnimo::GetNOFInEvent 0x10014440");
            return Value::ofInt(eventFrames(n));
        }
        int e = eventByName(p0.toStr());
        return Value::ofInt(e == -1 ? 0 : eventFrames(e));
    }
    // getEventName 0x10001a14: GetEventName of the current event, or of the one argument
    if (m == "GETEVENTNAME") {
        int n = a.size() == 1 ? a[0].toInt() : -1;
        // below -1 GetEventName 0x1000114f indexes +0x1dc with it
        if (n < -1 && strictMode()) strictCrash("CAnimo::GetEventName 0x100ad5d0");
        return Value::ofStr(eventName(n));
    }
    // getEventNumber 0x1000514b: the string argument is read but GetEventNo(int) gets the
    // current event, so it is always +0x220
    if (m == "GETEVENTNUMBER") {
        // getParameterString 0 is read (0x1003170e) and goes nowhere
        if (!a.empty()) (void)a[0].toStr();
        return Value::ofInt(ev);
    }
    if (m == "GETFRAMENAME") {
        // getFrameName 0x10003d9b -> CAnimo::getFrameName 0x10004ceb: (-1, -1) without
        // arguments; the event by number or GetEventNo(name) (-1 when missing), -1 = current
        int e = -1, fr = -1;
        if (!a.empty()) {
            // getParameter 0, then getParameterInteger 1 (rikn 0x10031086 / 0x10031095, riwc 0x1003d12b /
            // 0x1003d137, ric 0x100383ab / 0x100383b7)
            const Value p0 = a[0];
            fr = argInt(a, 1);
            e = isIntArg(p0) ? p0.i : eventByName(p0.toStr());
        }
        if (e == -1) e = ev;
        if (fr == -1) fr = frame;
        auto* r = frameRef(e, fr);
        return Value::ofStr(r ? frameName(e, fr) : "");
    }
    if (m == "GETFRAMENO") {
        // getFrameNo 0x100060b9: the image (GetFrameNo()) without arguments, else GetFrameNo
        // 0x10003ce2 (frame -1 current, -2 0, -3 last) or 0x10007973 (frame by exact name, -1)
        if (a.empty()) return Value::ofInt(image);
        // getParameter 0 and 1, each once (rikn 0x10031411 / 0x1003141f, riwc 0x1003d464 / 0x1003d470, ric
        // 0x100386e4 / 0x100386f0)
        const Value p0 = a[0];
        const Value p1 = a.size() > 1 ? a[1].get() : Value{};
        int e = isIntArg(p0) ? p0.i : eventByName(p0.toStr());
        if (e == -1) e = ev;
        if (a.size() > 1 && !isIntArg(p1)) {
            std::string n = p1.toStr();
            auto* E = event(e);
            if (E)
                for (size_t i = 0; i < E->frames.size(); i++)
                    if (frameName(e, (int)i) == n) return Value::ofInt((int)i);
            return Value::ofInt(-1);
        }
        int fr = a.size() > 1 ? p1.i : 0;
        if (fr == -3) return Value::ofInt(eventFrames(e) - 1);
        if (fr == -2) return Value::ofInt(0);
        if (fr == -1) return Value::ofInt(frame);
        return Value::ofInt(fr);
    }
    if (m == "ISPLAYING" && engine::game().animoIsPlayingByName) {
        // riwc 0x1003cdc0, ric 0x10038040: playing (the playable's vt 0x64 gives 1), and with an argument its
        // string (getParameterString, vt 0x40) equalsIgnoreCase the current event's name. an integer argument
        // is its text too, no event index as in rikn and rikwa
        bool p = isPlaying();
        if (p && !a.empty()) p = script::equalsIgnoreCase(eventName(ev), a[0].toStr());
        return Value::ofBool(p);
    }
    if (m == "ISPLAYING") {
        // isPlaying 0x10005f6a: optionally compares the current event name
        bool p = isPlaying();
        if (p && !a.empty()) {
            std::string cur = eventName(ev);
            // getParameter 0 once (0x10030ceb)
            const Value p0 = a[0];
            std::string want = isIntArg(p0) ? eventName(p0.i) : p0.toStr();
            p = script::equalsIgnoreCase(cur, want);
        }
        return Value::ofBool(p);
    }
    // isVisible 0x100015c3: +0x154
    if (m == "ISVISIBLE") return Value::ofBool(visible);
    if (m == "SETFPS") {
        // setFPS 0x10005718: getParameterInteger(0), a missing argument reads past the vector
        if (a.empty() && strictMode()) strictCrash("CMC_Runner::getParameter 0x1007e540 (SETFPS)");
        int v = argInt(a, 0);
        fps = v > 0 ? v : 1;
        return {};
    }
    // getFPS 0x1000319d -> CAnimo::getFPS, +0x244
    if (m == "GETFPS") return Value::ofInt(fps);
    if (m == "SETPRIORITY") {
        // setPriority 0x10004cfa: CRefreshScreen::SetPriority only, CMC_Animo+0x5c stays
        // on the player, which every ANIMO holding it sees
        if (en) en->canvas().setPriority(this, argInt(a, 0));
        return {};
    }
    // getPriority 0x10004728: CRefreshScreen::GetPriority, -1 off the canvas
    if (m == "GETPRIORITY") return Value::ofInt(en ? en->canvas().priority(this) : -1);
    if (m == "SETOPACITY" && engine::game().animoOpacityNoMod) {
        // riwc 0x1003e450, ric 0x100396d0: getParameterInteger(0)'s value straight to SetOpacity (vt 0x3c), a
        // byte. rikn and rikwa take it % 257 first
        if (a.empty() && strictMode()) strictCrash("CMC_Runner::getParameter (CMC_Animo_Runner::setOpacity 0x1003e450)");
        opacity = (uint8_t)(a.empty() ? 0 : a[0].toInt());
        return {};
    }
    if (m == "SETOPACITY") {
        // setOpacity 0x1000349a: SetOpacity(value % 257) as a byte
        opacity = (uint8_t)(argInt(a, 0) % 257);
        return {};
    }
    // getOpacity 0x10001d0c: +0xf8
    if (m == "GETOPACITY") return Value::ofInt(opacity);
    if (m == "NPLAY") {
        // nPlay 0x10003f9e: Play(GetEventName(GetEventNo(n)), f, 0) where f is -1, or with a
        // second argument parameter 0 again (the dll reads index 0 twice)
        int n = argInt(a, 0);
        int fr = a.size() > 1 ? n : -1;
        play(eventName(n), fr);
        return {};
    }
    if (m == "PLAYREVERSE") {
        // playReverse 0x10003297: an integer names the event, a string is the name, anything
        // else does nothing; the frame is -1, or parameter 0 again with a second argument
        // no argument: getParameter(0) 0x10033210 reads past the vector
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Runner::getParameter (PLAYREVERSE 0x10033210)");
            return {};
        }
        // getParameter 0 (0x1003322f), then with a second argument getParameterInteger 0 again (0x10033248): an
        // expression is calculated twice; the type test is of the first read
        const Value p0 = a[0];
        int fr = a.size() > 1 ? a[0].toInt() : -1;
        if (isIntArg(p0)) playReverse(eventName(p0.toInt()), fr);
        else if (p0.type == VType::Str) playReverse(p0.toStr(), fr);
        return {};
    }
    if (m == "LOAD") {
        // load 0x10004692 -> CMC_Animo::load(name, true); a fresh player off the canvas gets
        // no CMC_Animo observer (setNotifier sits in the canvas branch)
        if (missing(a, 0)) return {};
        std::string f = a[0].toStr();
        load(f, true);
        return {};
    }
    return callLater(ctx, m, a, en, cont);
}

Value Animo::callLater(script::Ctx& ctx, const std::string& m, script::Args& a, engine::Engine* en, Container* cont) {
    if (m == "GETPIXEL") {
        // getPixel 0x10002202: the 16 bit pixel under a screen point, 0 outside
        int x = argInt(a, 0), y = argInt(a, 1);
        const formats::Bitmap* b = frameBitmap(image);
        int ox = drawnX(), oy = drawnY();
        if (!b || x < ox || x >= ox + w_ || y < oy || y >= oy + h_) return Value::ofInt(0);
        // the bounds use the position but the index does not (same as the IMAGE runner)
        size_t i = (size_t)w_ * y + x;
        // Rotozoomer 0x100b9ee7 writes only the alpha outside the frame, the pixel there is what malloc left
        if (strictMode() && own_->rotated.count(image) && i < b->px.size() && b->px[i] == 0 && i < b->alpha.size() &&
            b->alpha[i] == 0)
            strictCrash("CMC_Animo_Runner::getPixel 0x10032010 (a turned frame's unwritten pixel)");
        return Value::ofInt(i < b->px.size() ? (int16_t)b->px[i] : 0);
    }
    if (m == "GETALPHA") {
        // getAlpha 0x10006398: the current frame's alpha byte under a screen point, signed,
        // 0 outside; the index is relative to GetPosition here. no alpha channel reads a null
        // pointer in the dll, 0 here
        int x = argInt(a, 0), y = argInt(a, 1);
        const formats::Bitmap* b = frameBitmap(image);
        int ox = drawnX(), oy = drawnY();
        if (!b || x < ox || x >= ox + w_ || y < oy || y >= oy + h_) return Value::ofInt(0);
        if (!b->hasAlpha()) {
            if (strictMode()) strictCrash("CMC_Animo_Runner::getAlpha 0x10031df0 (no alpha)");
            return Value::ofInt(0);
        }
        size_t i = (size_t)w_ * (y - oy) + (x - ox);
        if (engine::game().annRleAlpha && strictMode()) {
            // riu 0x10030080 (listing 0x100300ae): the byte at the animo's +0x9c, the pointer updateWithCurrentFrame
            // 0x1000ae30 copied (a packed frame's rle stream, gfxAlphaBytes); past it the heap (0 here). unreachable
            // in riu. strict mode's only, as every packed read
            size_t n = 0;
            const uint8_t* al = gfxAlphaBytes(n);
            if (!al || i >= n) return Value::ofInt(0);
            return Value::ofInt((int)(int8_t)al[i]);
        }
        return Value::ofInt(i < b->alpha.size() ? (int)(int8_t)b->alpha[i] : 0);
    }
    if (m == "CLEARCLIPPING") {
        // clearClipping 0x100025f9: SetClippingRect(0, 0, 0, 0)
        clip = {};
        return {};
    }
    if (m == "SETCLIPPING") {
        // setClipping 0x10001af5: one argument takes that object's GetBoundingBox (screen
        // coordinates, used as they are), else (x0, y0, x1, y1); kept relative to GetPosition
        if (a.size() == 1) {
            gfx::Drawable* g = graphicsObject(cont, a[0].toStr());
            clip = g ? g->boundingBox() : gfx::Rect{};
        } else {
            clip = {argInt(a, 0), argInt(a, 1), argInt(a, 2), argInt(a, 3)};
        }
        return {};
    }
    // invalidate 0x10001244: Invalidate(), the canvas is redrawn every frame here. risp's "invalidate" (0x100266e0)
    // / riu's invalidate 0x10030370: vt 0x8c / 0x94 on the animo, a region while they run
    if (m == "INVALIDATE") {
        if (gfx::regionDll()) gfx::Canvas::gfxInvalidate(*this);
        return {};
    }
    if (m == "ISNEAR") {
        // isNear 0x10004f98: (object, percent) via its GetBoundingBox, else (x0, y0, x1, y1, percent)
        if (a.size() == 2) {
            // getParameterString 0, the object looked up, then getParameterInteger 1 whether or not there is one
            // (rikn 0x100317ef / 0x1003181d, riwc 0x1003d781 / 0x1003d7ad, ric 0x10038a01 / 0x10038a2d, riu
            // 0x1002fc17 / 0x1002fc43)
            gfx::Drawable* g = graphicsObject(cont, a[0].toStr());
            const int dist = argInt(a, 1);
            // a missing object: isNear(NULL) 0x10001dd9 calls through it
            if (!g) {
                if (strictMode()) strictCrash("CGraphicsObject::isNear 0x100b90c0 (no object)");
                return Value::ofBool(false);
            }
            touchFreedGfx(g, "CGraphicsObject::isNear 0x100b90c0 (the other graphic ~CButton 0x100a3130 deleted)");
            return Value::ofBool(isNear(g->boundingBox(), dist));
        }
        // 0, 1, 2, 3, then 4 (the brace list is read in order)
        const gfx::Rect box{argInt(a, 0), argInt(a, 1), argInt(a, 2), argInt(a, 3)};
        const int dist = argInt(a, 4);
        return Value::ofBool(isNear(box, dist));
    }
    // isInside 0x1000750e (x, y, alpha) / isAt 0x10004c82 (x, y, alpha)
    // both: getParameterInteger 0, 1, then getParameterBool 2 (rikn 0x10031a49.. / 0x100333af.., riwc 0x1003d936.. /
    // 0x1003f16c.., ric 0x10038bb6.. / 0x1003a07c.., riu 0x1002fdc6..)
    if (m == "ISINSIDE" || m == "ISAT") {
        const int x = argInt(a, 0);
        const int y = argInt(a, 1);
        const bool alpha = argBool(a, 2);
        return Value::ofBool(m == "ISINSIDE" ? isInside(x, y, alpha) : isAt(x, y, alpha));
    }
    if (m == "PLAYRAND") {
        // playRand 0x10005c8b: addRandomPlayable(this, (double)times per minute, repeats, name)
        // getParameterString 0, getParameterInteger 1, 2, in that order (rikn 0x10031b23.., riwc 0x1003d9d5.., ric
        // 0x10038c55.., riu 0x1002fe65..)
        const std::string name = argStr(a, 0);
        const int times = argInt(a, 1);
        const int repeats = argInt(a, 2);
        addRandom((double)times, repeats, name);
        return {};
    }
    if (m == "MONITORCOLLISION") {
        // monitorCollision 0x10003edb: CMC_Scene::monitorCollisions(player, alpha, observer)
        // registers once (the alpha choice of the first call stays), then the flag is set
        sceneMonitorCollisions(argBool(a, 0));
        player_->monitorCollisions = true;
        return {};
    }
    if (m == "REMOVEMONITORCOLLISION") {
        // removeMonitorCollision 0x10005a60: removeCollisionsMonitoring, flag cleared
        removeCollisionsMonitoring();
        player_->monitorCollisions = false;
        return {};
    }
    // setForward 0x10005ff6 / setBackward 0x100044c6: +0x23c, the direction step() takes
    if (m == "SETFORWARD") return reverse = false, Value{};
    if (m == "SETBACKWARD") return reverse = true, Value{};
    if (m == "MERGEALPHA") {
        // mergeAlpha 0x100040d9 (body N 0x10032280, W 0x100325d0): getParameterInteger 0 and 1,
        // getParameterString 2 (past the vector without them), getGraphicsObject, then
        // CGraphicsObject::mergeAlpha 0x100bba60 on +0x58 when the object is found; the three
        // parameters flushed
        missing(a, 0);
        missing(a, 1);
        missing(a, 2);
        gfx::Drawable* g = graphicsObject(cont, argStr(a, 2));
        if (g) touchFreedGfx(this, "CGraphicsObject::mergeAlpha 0x100bba60 (the CAnimo ~CButton 0x100a3130 deleted)");
        touchFreedGfx(g, "CGraphicsObject::mergeAlpha 0x100bba60 (the mask ~CButton 0x100a3130 deleted)");
        if (!g) return {};
        int x = argInt(a, 0), y = argInt(a, 1);
        // +0xb0 is the current frame's alpha, turned or not
        mergeAlpha(this, w_, h_, [&](size_t& n) -> uint8_t* {
            n = 0;
            formats::Bitmap* dst = mutableFrame(image);
            if (!dst || !dst->hasAlpha()) return nullptr;
            n = dst->alpha.size();
            return dst->alpha.data();
        }, x, y, g);
        return {};
    }
    if (m == "GETMAXWIDTH" || m == "GETMAXHEIGHT") {
        // CAnimo6::GetMaxWidth 0x10005e3e / GetMaxHeight 0x100026da over all images: each frame's
        // vtable 0xc4 / 0xc8 (+0x38 / +0x3c), a turned RiKN frame's new size
        int best = 0;
        for (int i = 0; i < numImages(); i++) {
            best = std::max(best, m == "GETMAXWIDTH" ? frameW(i) : frameH(i));
        }
        return Value::ofInt(best);
    }
    if (m == "SETASBUTTON") {
        // setAsButton 0x10003143 -> CMC_Animo::setAsButton 0x100048db: +0x62, +0x64 (active
        // cursor), Play("ONNOEVENT"), focus cleared; the mouse listener comes from the handlers
        asButton = argBool(a, 0);
        activeCursor = argBool(a, 1);
        player_->play("ONNOEVENT", 0);
        focused = false;
        return {};
    }
    if (m == "SETONFF") {
        // setOnFirstFrame 0x1000485e: the argument, true without one
        onFirstFrame = a.empty() ? true : a[0].toBool();
        return {};
    }
    if (m == "SETVOLUME") {
        // setVolume 0x10007063: (v - 800) * 3200 / 800 centibels, -10000 from -3100 down,
        // to every preloaded frame sound
        int v = (int)((uint32_t)(argInt(a, 0) - 800) * 3200u) / 800;
        if (v <= -3100) v = -10000;
        own_->volumeCb = v;
        own_->hasVolume = true;
        for (auto& [k, s] : own_->frameSounds) s->setVolume(v);
        return {};
    }
    if (m == "SETPAN") {
        // setPanning 0x10002135: (v - 400) * 3200 / 800 / 2, clamped to -10000 / 10000 past 3100
        // ric 0x100397c0 (and its run's case 0x35) divides by 400, not 1600 (idiv by 0x190)
        int v = engine::game().animoPanBy400 ? (int)((uint32_t)(argInt(a, 0) - 400) * 3200u) / 400
                                             : (int)((uint32_t)(argInt(a, 0) - 400) * 3200u) / 800 / 2;
        if (v <= -3100) v = -10000;
        else if (v >= 3100) v = 10000;
        own_->panCb = v;
        own_->hasPan = true;
        for (auto& [k, s] : own_->frameSounds) s->setPan(v);
        return {};
    }
    if (m == "SETFREQ") {
        // setFrequency 0x10005669: the value as it is
        own_->freq = argInt(a, 0);
        own_->hasFreq = true;
        for (auto& [k, s] : own_->frameSounds) s->setFrequency(own_->freq);
        return {};
    }
    if (m == "SETANCHOR") {
        // setAnchor 0x100066d1: one argument names a point of GetPosition + Size (exact case,
        // anything else is (0, 0)), otherwise (x, y)
        int x = 0, y = 0;
        if (a.size() == 1) {
            int px = drawnX(), py = drawnY(), w = w_, h = h_;
            std::string s = a[0].toStr();
            if (s == "CENTER") x = px + w / 2, y = py + h / 2;
            else if (s == "LEFTUPPER") x = px, y = py;
            else if (s == "RIGHTUPPER") x = px + w, y = py;
            else if (s == "LEFTLOWER") x = px, y = py + h;
            else if (s == "RIGHTLOWER") x = px + w, y = py + h;
            // ric 0x10039880 compares CENTER and the four corners only (lst 0x1003999a..0x10039d56):
            // LEFT, RIGHT, TOP and BOTTOM stay (0, 0)
            else if (engine::game().animoAnchorCorners) {
            } else if (s == "LEFT") x = px, y = py + h / 2;
            else if (s == "RIGHT") x = px + w, y = py + h / 2;
            else if (s == "TOP") x = px + w / 2, y = py;
            else if (s == "BOTTOM") x = px + w / 2, y = py + h;
        } else {
            x = argInt(a, 0);
            y = argInt(a, 1);
        }
        anchorX = x;
        anchorY = y;
        return {};
    }
    if (m == "GETANCHOR") {
        // getAnchor 0x10003765: the object named by the argument gets its vtable 0xa4 call with
        // x, then with y: an ARRAY adds both, a variable is cleared twice
        Object* o = cont ? cont->getObject(argStr(a, 0)) : nullptr;
        if (!o && strictMode()) strictCrash("CMC_Animo_Runner::getAnchor 0x10033440 (no object)");
        if (auto* arr = dynamic_cast<Array*>(o)) {
            arr->items.push_back(Value::ofInt(anchorX));
            arr->items.push_back(Value::ofInt(anchorY));
        } else if (auto* v = dynamic_cast<Variable*>(o)) {
            v->clear();
            v->clear();
        }
        return {};
    }
    if (m == "FLIPH" || m == "FLIPV") {
        // flipH 0x10001578 (body N 0x100330c0, W 0x100333f0) / flipV 0x100075b3 (N 0x10033100,
        // W 0x10033430) -> CAnimo6::FlipH 0x100afb30 / FlipV 0x1000535d on +0x58: every frame
        // object of +0x228 (count +0x210, unchecked), its vtable 0x94 / 0x98, then Invalidate
        // (vtable 0x104, W 0x108)
        bool rows = m == "FLIPH";
        for (int i = 0; i < numImages(); i++) flipFrame(i, rows);
        // ric's flipH 0x10039e20 / flipV 0x10039e50 (riwc 0x1003ef10 / 0x1003ef40): Invalidate() after, a region while they run
        if (gfx::regionDll() == 3) gfx::Canvas::gfxInvalidate(*this);
        return {};
    }
    if (m == "RESETFLIPS") {
        // resetFlip 0x10001f23 (body N 0x10033140, W 0x10033470) -> CAnimo6::resetFlips 0x100afbb0:
        // every frame's CGraphicsObject::resetFlips 0x10006235 (vtable 0x9c): FlipV when its
        // +0x8d is 1, then FlipH when its +0x8c is 1
        touchFrames("CAnimo6::resetFlips 0x100afbb0 (vt 0x9c of a CFrame ~CButton 0x100a3130 deleted)");
        for (int i = 0; i < numImages(); i++) {
            if (i < (int)own_->flipV.size() && own_->flipV[i]) flipFrame(i, false);
            if (i < (int)own_->flipH.size() && own_->flipH[i]) flipFrame(i, true);
        }
        // ric's resetFlip 0x10039e80 (riwc 0x1003ef70): Invalidate() after
        if (gfx::regionDll() == 3) gfx::Canvas::gfxInvalidate(*this);
        return {};
    }
    if (m == "REPLACECOLOR") {
        // replaceColor 0x10004061 (body 0x10033560) -> CAnimo6::replace_color 0x10006e1f on every
        // frame: (r, g, b) old and new, packed by the window depth (CRefreshScreen+0x48 == 15 at
        // 0x100335e0: 555 with every channel masked, else 565 with r unmasked), as shorts
        auto pack = [&](int r, int g, int b) {
            if (en && en->canvas().bpp == 15)
                return (uint16_t)(((((r >> 3) & 0x1f) << 5 | ((g >> 3) & 0x1f)) << 5) | ((b >> 3) & 0x1f));
            return (uint16_t)((((r >> 3) << 6 | ((g >> 2) & 0x3f)) << 5) | ((b >> 3) & 0x1f));
        };
        // getParameterInteger 0..5 in order (0x10033582..0x100335d0)
        const int v0 = argInt(a, 0), v1 = argInt(a, 1), v2 = argInt(a, 2);
        const int v3 = argInt(a, 3), v4 = argInt(a, 4), v5 = argInt(a, 5);
        uint16_t from = pack(v0, v1, v2);
        uint16_t to = pack(v3, v4, v5);
        for (int i = 0; i < numImages(); i++) {
            formats::Bitmap* b = mutableImage(i);
            if (!b || b->px.empty()) {
                // CGraphicsObject::replace_color: no data, or a zero count the loop takes as 2^32
                if (strictMode()) strictCrash("CGraphicsObject::replace_color 0x100bccd0 (frame without data)");
                continue;
            }
            for (auto& p : b->px)
                if (p == from) p = to;
        }
        return {};
    }
    if (m == "DRAWONTO") {
        // drawOnto 0x10005bb4 (body 0x10033180): getGraphicsObject(argument 0), the int argument 1
        // with exactly two arguments (addObject does not use it), then CGraphicsObject::addObject
        // 0x10004c50 on the target when found. only IMAGE paints its queue (redrawInto)
        std::string target = argStr(a, 0);
        gfx::Drawable* t = graphicsObject(cont, target);
        if (a.size() == 2) argInt(a, 1);
        touchFreedGfx(t, "CGraphicsObject::addObject 0x100bc720 (the target ~CButton 0x100a3130 deleted)");
        if (t) touchFreedGfx(this, "CGraphicsObject::addObject 0x100bc720 (the CAnimo ~CButton 0x100a3130 deleted)");
        if (auto* img = dynamic_cast<Image*>(t)) {
            img->addObject(this);
            drawnOnto_.push_back(target);
        }
        return {};
    }
    // ISPAUSED is not in prepareMthHashSet for ANIMO
    if (m == "ADDBEHAVIOUR") {
        Value r = Object::call(ctx, m, a);
        verifyHandlers();
        return r;
    }
    return Object::call(ctx, m, a);
}

// CAnimo::SetEventFrame 0x100ad7d0 (RiKN): the frame's dx, dy once. this dll has no rotateRZ base.
// built for every game, so a build of one game links it
void frameOffsetRikn(int& px, int& py, int&, int&, int dx, int dy) {
    px += dx;
    py += dy;
}

}
