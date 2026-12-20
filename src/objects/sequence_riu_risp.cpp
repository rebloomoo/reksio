// riu's sequences: PIKLIB71's CSequencedPlayable, CSpeakingAnimation, CSimpleAnimation and CMC_Sequence
// (RiU-piklib71/PIKLIB71.dll). risp's PIKLib61 has the same model
//: it shares these, with its own differences behind the risp-seq
// GameProfile fields and its CMC_Sequence in objects/sequence_risp.cpp. the shared code hands a call here when
// GameProfile::seqOps is set (engine/game_seq_riu.cpp).
//
// the model differs from every later dll: a group listens to nothing (its onPlayableFinished 0x1008ddc0 gives false),
// it moves on only when CAnimationManager::domodal calls next; nothing notifies "started" (no notify(1) in any play);
// only the tree's root is a notifier of the CMC_Sequence, which raises ONFINISHED^<the root's last event> (or the
// plain ONFINISHED when no such handler is there). setNotifier is used where the later dlls add a notifier: a speaking
// node takes over its animation's and its sound's notifier lists, a group its children's
#include "objects/sequence.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/animo.h"
#include "objects/collections.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/interp.h"
#include "script/xstring.h"

namespace bloomoo::objects {

// ---- CSequencedPlayable -----------------------------------------------------------------

// setNotifier(child, +0x6c), setParameter (play only), the child's play (vt 0x2c), accure 0x1008df80. the child's list
// then holds this group alone: a CSound4 child (a SIMPLE .WAV, the CSound4 a scene SOUND may share through the
// resources) loses every other notifier, the scene SOUND's too
void SeqGroup::startRiu(SeqNode* c) {
    if (auto* w = dynamic_cast<SeqWav*>(c)) w->player->setNotifier(this, nullptr);
    c->observer = nullptr;
    c->sequence = nullptr;
    c->play();
    // risp's play 0x1004df50 / seek 0x1004e2a0 / next 0x1004e390 call no accure
    if (engine::game().seqNoAccure) return;
    c->setVolume(volumeCb);
    c->setPanning(panCb);
    if (freq > 0) c->setFrequency(freq);
}

// play 0x1008d080: no notify. mode 1 as the others (current 0, the start loop while the child does not wait); mode 2
// only while not playing: rand() % the child count (an empty group divides by 0); mode 3 the parameter's first byte
// in range: the parameter becomes getParameter (vt 0x24: Right(1)), then that child
void SeqGroup::playRiu() {
    const int n = (int)children.size();
    if (mode == 1) {
        current = 0;
        if (n <= 0) return;
        counter = -1;
        while (true) {
            if (counter >= 0) current++;
            SeqNode* c = children[(size_t)current];
            c->parameter = parameter;
            startRiu(c);
            bool wait = c->waitMode;
            counter++;
            if (counter >= (int)children.size() - 1 || wait) break;
        }
        playingFlag = true;
    } else if (mode == 2) {
        if (playingFlag) return;
        int r = crtRand();
        if (n == 0) {
            if (strictMode()) strictCrash("CSequencedPlayable::play 0x1008d080 (rand() % 0: no child)");
            return;
        }
        current = r % n;
        SeqNode* c = children[(size_t)current];
        c->parameter = parameter;
        startRiu(c);
        playingFlag = true;
        counter++;
    } else if (mode == 3 && !parameter.empty()) {
        int i = seqParamIndex((signed char)parameter[0]);
        if (i < 0 || i >= n) return;
        // getParameter 0x1008d7e0: longer than 1 and mode 3: Right(1), else ""
        parameter = parameter.size() > 1 ? parameter.substr(1) : "";
        SeqNode* c = children[(size_t)i];
        c->parameter = parameter;
        startRiu(c);
        current = i;
        playingFlag = true;
    }
}

// stop 0x1008d3e0: +0x74 set and playing: the child's stop(true) whatever the argument, the playing bit off, and
// notify 3 when the argument is set
void SeqGroup::stopRiu(bool n) {
    if (current == -1 || !playingFlag) return;
    if (current < 0 || current >= (int)children.size()) {
        if (strictMode()) strictCrash("CSequencedPlayable::stop 0x1008d3e0 (+0x74 outside the children)");
    } else {
        children[(size_t)current]->stop(true);
    }
    playingFlag = false;
    if (n) notify(3);
}

// pause 0x1008d430 / resume 0x1008d460: playing (paused) only, the child at +0x74 with no test
void SeqGroup::pauseRiu() {
    if (!playingFlag) return;
    if (current < 0 || current >= (int)children.size()) {
        if (strictMode()) strictCrash("CSequencedPlayable::pause 0x1008d430 (+0x74 outside the children)");
    } else {
        children[(size_t)current]->pause();
    }
    paused = true;
}

void SeqGroup::resumeRiu() {
    if (!paused) return;
    if (current < 0 || current >= (int)children.size()) {
        if (strictMode()) strictCrash("CSequencedPlayable::resume 0x1008d460 (+0x74 outside the children)");
    } else {
        children[(size_t)current]->resume();
    }
    paused = false;
}

// seek 0x1008d490: the child at +0x74 stopped (1), no test; -4 one on when not the last, -3 one back when not the
// first, -2 the last, -1 the first, any other i itself; that child setNotifier, play, accure (no parameter)
void SeqGroup::seekRiu(int i) {
    const int n = (int)children.size();
    if (current < 0 || current >= n) {
        if (strictMode()) strictCrash("CSequencedPlayable::seek 0x1008d490 (+0x74 outside the children)");
    } else {
        children[(size_t)current]->stop(true);
    }
    switch (i) {
    case -4:
        if (current < n - 1) current++;
        break;
    case -3:
        if (current > 0) current--;
        break;
    case -2: current = n - 1; break;
    case -1: current = 0; break;
    default: current = i; break;
    }
    if (current < 0 || current >= n) {
        if (strictMode()) strictCrash("CSequencedPlayable::seek 0x1008d490 (a child past the array)");
        return;
    }
    startRiu(children[(size_t)current]);
}

// next 0x1008d540 (the animation manager's): no pause test. mode 1: the child at +0x74 not playing: the next one with
// that child's parameter (vt 0x1c), or stop(true) after the last; modes 2 and 3: stop(true) once it is not playing
void SeqGroup::nextRiu() {
    if (current == -1) return;
    if (mode != 1 && mode != 2 && mode != 3) return;
    if (current < 0 || current >= (int)children.size()) {
        if (strictMode()) strictCrash("CSequencedPlayable::next 0x1008d540 (+0x74 outside the children)");
        return;
    }
    SeqNode* c = children[(size_t)current];
    if (c->isPlaying()) return;
    if (mode == 1 && counter < (int)children.size() - 1) {
        parameter = c->parameter;
        current++;
        SeqNode* d = children[(size_t)current];
        d->parameter = parameter;
        startRiu(d);
        counter++;
        return;
    }
    stop(true);
}

// ---- CSimpleAnimation (unexported, vtable 0x100b7670) ------------------------------------

// play (0x1008e3d0): the animation's +0x1c0 the event, its CPlayable::play; no notify, no notifier (the class has no
// CPlayableObserver side)
void SeqAnimoEvent::playRiu() {
    if (!animo) {
        if (strictMode()) strictCrash("CSimpleAnimation::play 0x1008e3d0 (no animation)");
        return;
    }
    animo->ev = event;
    animo->playCurrent();
}

// ---- CSpeakingAnimation -------------------------------------------------------------------

// setAnimation 0x10092500: the current scene's object of that name gives CMC_Animo::getAnimo whatever its type (no
// addSeq: PIKLIB71 has no CMC_Animo list), the old animation not let go of; with none, the file part as the others
void SeqSpeaking::setAnimationRiu(const std::string& n) {
    animoName = n;
    if (scene_)
        if (Object* o = scene_->getObject(n)) {
            auto* a = dynamic_cast<Animo*>(o);
            if (!a && strictMode()) strictCrash("CMC_Animo::getAnimo 0x10092500 (not an ANIMO)");
            animo_ = a && a->hasPlayer() ? a->player() : nullptr;
            if (a && animo_) {
                // the port's lifetime only: the player goes with that object
                Animo* p = animo_;
                listOn(a);
                a->addSeq(this, nullptr, [this, a, p]() {
                    if (animo_ == p) animo_ = nullptr;
                    unlistFrom(a);
                });
                sceneAnimo_ = a;
            }
        }
    setAnimationFile(n);
}

// apply(CXString) 0x100928c0: the old sound given back to the resources (remove, no removeNotifier); no scene SOUND:
// the resources' CSound4 of that name or a new CSound4(window, name, true, false) added to them; the name kept (+4).
// no notifier here, play sets it
void SeqSpeaking::applyRiu(const std::string& w) {
    UnitResources& ur = unitResources(eng_);
    sceneSound_ = false;
    if (sound_) {
        if (!engine::SoundPlayer::alive(sound_)) {
            if (strictMode()) strictCrash("CSpeakingAnimation::apply 0x100928c0 (freed sound)");
        } else {
            ur.remove(sound_);
        }
    }
    sound_ = nullptr;
    auto p = std::static_pointer_cast<engine::SoundPlayer>(ur.get(w, 'S'));
    if (!p) {
        p = seqNewSound(eng_, w);
        ur.add(w, 'S', p);
    }
    if (res_) res_->held.push_back(p);
    sound_ = p.get();
    wav = w;
}

// apply(CPlayable*) 0x10092890: +0x74 that playable, then its setNotifier(this)
void SeqSpeaking::applyRiu(engine::SoundPlayer* p) {
    sound_ = p;
    if (!p) {
        if (strictMode()) strictCrash("CSpeakingAnimation::apply 0x10092890 (setNotifier on null)");
        return;
    }
    p->setNotifier(this, soundNotifierRiu(p));
}

std::function<void(int)> SeqSpeaking::soundNotifierRiu(engine::SoundPlayer* p) {
    std::weak_ptr<int> alive = alive_;
    return [alive, p, this](int code) {
        if (!alive.expired() && sound_ == p) onFinishedRiu(1, code);
    };
}

std::function<void(int)> SeqSpeaking::animoObserverRiu(Animo* a) {
    std::weak_ptr<int> alive = alive_;
    return [alive, a, this](int code) {
        if (!alive.expired() && animo_ == a) onFinishedRiu(0, code);
    };
}

// play 0x10092a40: +0x81 / +0x82 cleared; with an animation: playing, setNotifier on the animation's CPlayable (its
// CMC_Animos stop hearing it), the sound loaded (CSound4::load, no test), volume, panning, a frequency above 0;
// STARTING: PREFIX_START on the animation and, when that does not play, the sound (setNotifier, play) and playOnOf;
// else the sound and playOnOf at once
void SeqSpeaking::playRiu() {
    soundStarted_ = false;
    finishing_ = false;
    if (!animo_) return;
    playingFlag = true;
    animo_->setNotifier(this, animoObserverRiu(animo_));
    if (!sound_) {
        if (strictMode()) strictCrash("CSpeakingAnimation::play 0x10092a40 (CSound4::load on null)");
        return;
    }
    sound_->load();
    // risp's play 0x10052b30: CSound4::load alone
    if (!engine::game().seqNoAccure) {
        sound_->setVolume(volumeCb);
        sound_->setPan(panCb);
        if (freq > 0) sound_->setFrequency(freq);
    }
    if (starting) {
        animo_->play(withPrefix("START"), 0);
        if (animo_->isPlaying()) return;
    }
    soundStarted_ = true;
    applyRiu(sound_);
    sound_->play();
    playOnOfRiu();
}

// stop 0x10092c20: the argument is not read. the playing bit off; the sound's Stop (vt 0xb0: the buffer only, its
// finish still comes on the manager's next pass) and Flush; the animation's Stop (vt 0xc8: StopNoNotify unless
// stopped); this taken off the animation's notifiers (no test of +0x78). no notify
void SeqSpeaking::stopRiu(bool) {
    playingFlag = false;
    if (sound_) {
        sound_->halt();
        sound_->flush();
    }
    if (animo_) {
        animo_->stopNoNotify();
        animo_->removeObserver(this);
    } else if (strictMode()) {
        strictCrash("CSpeakingAnimation::stop 0x10092c20 (removeNotifier on a null animation)");
    }
}

// playOnOf 0x10092070: the sound's IsPlaying (vt 0xb8) false: finish; else a talk event drawn as the others do, rand()
// % the event count with no test of 0
void SeqSpeaking::playOnOfRiu() {
    if (!sound_->isPlayingBeforeDraw(script::upper(name))) {
        finishRiu();
        return;
    }
    int n = animo_->numEvents();
    if (n <= 0) {
        crtRand();
        if (strictMode()) strictCrash("CSpeakingAnimation::playOnOf 0x10092070 (rand() % 0: no event)");
        return;
    }
    animo_->play(pickTalk(n), 0);
}

// finish 0x10092e10: +0x82 set; the animation not playing or hidden: stop(true), notify 3; else its CPlayable
// stop(true) (whose notify 3 reaches onPlayableFinished here at once: the node stops and notifies there), then with
// ENDING PREFIX_END, and PREFIX_STOP when that does not play, and stop, notify 3 when neither does
void SeqSpeaking::finishRiu() {
    finishing_ = true;
    if (!animo_) {
        if (strictMode()) strictCrash("CSpeakingAnimation::finish 0x10092e10 (no animation)");
        return;
    }
    if (!(animo_->isPlaying() && animo_->visible)) {
        stop(true);
        notify(3);
        return;
    }
    Animo* a = animo_;
    a->stop(true);
    if (!ending || !animo_) return;
    animo_->play(withPrefix("END"), 0);
    if (animo_->isPlaying()) return;
    animo_->play(withPrefix("STOP"), 0);
    if (animo_->isPlaying()) return;
    stop(true);
    notify(3);
}

// onPlayableFinished 0x10092cd0 (the observer side's 0x1008e360). the sound: finish, whatever the node does now (stop
// leaves this its notifier). the animation: the sound started when it was not (setNotifier, play); +0x82 set:
// stop(true) and notify 3; else playOnOf. started and tick are CPlayableObserver's empty 0x10007f20
void SeqSpeaking::onFinishedRiu(int from, int code) {
    if (code != 3) return;
    if (from == 1) {
        finishRiu();
        return;
    }
    if (!soundStarted_) {
        soundStarted_ = true;
        if (!sound_) {
            if (strictMode()) strictCrash("CSpeakingAnimation::onPlayableFinished 0x10092cd0 (no sound)");
            return;
        }
        applyRiu(sound_);
        sound_->play();
    }
    if (finishing_) {
        stop(true);
        notify(3);
        return;
    }
    playOnOfRiu();
}

// ---- CMC_Sequence ---------------------------------------------------------------------------

// init 0x1006a1b0: the unit's resources manager (vt 0x7c), CMultimediaSequenceCreator::load 0x10082470 into +0x40
// (an older tree left as it is); the root's addNotifier(this) and addNotifier(the unit, whose CPlayableObserver
// slots are the empty 0x10007f20), with no test of the root; then CMC_Object::init (ONINIT)
void Sequence::initRiu() {
    if (loaded_) leaked_.push_back(std::move(tree_));
    tree_ = SeqTree{};
    loaded_ = false;
    engine::Engine* en = container_ ? container_->engine() : nullptr;
    if (en) {
        auto data = platform::vfs().read(engine::resolveFile(file_, container_->fileDir()));
        if (data) {
            loaded_ = true;
            tree_ = loadSequence(*en, container_, *data, file_);
        }
    }
    if (tree_.root) {
        tree_.root->sequence = [this](SeqNode* n, int code) { onPlayableRiu(n, code); };
    } else if (strictMode()) {
        strictCrash("CMC_Sequence::init 0x1006a1b0 (CPlayable::addNotifier on a null root)");
    }
    Object::init();
}

// onPlayableStarted 0x10069f50 / onPlayableFinished 0x1006a080, the root's alone: with the +0x28 flag [3] / [4],
// onSignal of SIGNAL^ + the root's getLastPlayedEvent (vt 0x94, +0x54) upper cased, and the plain SIGNAL when that
// finds no handler (onSignal 0x1005eb60 false)
void Sequence::onPlayableRiu(SeqNode*, int code) {
    const char* sig = code == 1 ? "ONSTARTED" : code == 3 ? "ONFINISHED" : nullptr;
    if (!sig || !signalFlag(sig)) return;
    if (!tree_.root) {
        if (strictMode()) strictCrash("CMC_Sequence::onPlayableFinished 0x1006a080 (getLastPlayedEvent on a null +0x40)");
        return;
    }
    if (!onSignal(std::string(sig) + "^" + script::upper(tree_.root->lastEvent))) onSignal(sig);
}

// CMC_Sequence_Runner::run 0x1006a600: ids 1..10 of prepareMthHashSet 0x1006a860 (PLAY STOP PAUSE RESUME SHOW HIDE
// ISPLAYING SETVOLUME SETPAN SETFREQ; GETEVENTNAME and GETPLAYING are not there: runnerLacksRiuSeq). every handler
// reads getSequence 0x10069c40 (+0x40) and calls through it
Value Sequence::callRiu(script::Ctx& ctx, const std::string& m, script::Args& a) {
    static const char* const kMethods[] = {"PLAY", "STOP", "PAUSE", "RESUME", "SHOW",
                                           "HIDE", "ISPLAYING", "SETVOLUME", "SETPAN", "SETFREQ"};
    bool known = false;
    for (const char* k : kMethods) known = known || m == k;
    if (!known) return Object::call(ctx, m, a);
    SeqNode* r = tree_.root;
    if (!r) {
        if (strictMode()) strictCrash("CMC_Sequence_Runner::run 0x1006a600 (no sequence: +0x40 null)");
        return {};
    }
    auto need = [&](size_t n, const char* fn) {
        if (a.size() >= n) return true;
        if (strictMode()) strictCrash(fn);
        return false;
    };
    if (m == "PLAY") {
        // play 0x1006a310: one argument plays that event (vt 0x28). any other count: argument 1 names an object,
        // its vt 0x94 (GETSIZE) and 0x60 (GET) used with no test; each 'x' / 'X' of the event's parameter up to that
        // size becomes CMultimediaSequenceCreator::getParameter of the next item's value; the result goes to the
        // root's own parameter (setParameter(CXString) 0x10002440, +0x34), which play(event) then overwrites
        if (a.size() == 1) {
            r->playEvent(a[0].toStr());
            return {};
        }
        if (!need(2, "CMC_Sequence_Runner::play 0x1006a310 (missing argument)")) return {};
        std::string ev = a[0].toStr();
        Object* v = ctx.cont ? ctx.cont->getObject(a[1].toStr()) : nullptr;
        auto* arr = dynamic_cast<Array*>(v);
        if (!arr) {
            if (strictMode()) strictCrash("CMC_Sequence_Runner::play 0x1006a310 (vt 0x94 of no ARRAY)");
            return {};
        }
        std::string par = r->lookupEvent(ev);
        int k = 0;
        for (int i = 0; i < (int)arr->items.size() && i < (int)par.size(); i++) {
            if (par[i] != 'x' && par[i] != 'X') continue;
            int n = seqArrayItemRaw(arr->items[(size_t)k++]);
            par[i] = (char)(n < 9 ? n + '1' : n < 0x22 ? n + '8' : n + '?');
        }
        r->parameter = par;
        r->playEvent(ev);
        return {};
    }
    if (m == "STOP") {
        // stop 0x1006a4f0: TRUE without an argument, no isPlaying test
        r->stop(a.empty() ? true : a[0].toBool());
        return {};
    }
    if (m == "PAUSE") return r->pause(), Value{};
    if (m == "RESUME") return r->resume(), Value{};
    // show 0x1006a590 / hide 0x1006a5b0: CPlayable::show / hide, setVisibility (vt 0x84) true / false
    if (m == "SHOW") return r->setVisibility(true), Value{};
    if (m == "HIDE") return r->setVisibility(false), Value{};
    if (m == "ISPLAYING") return Value::ofBool(r->isPlaying());
    if (!need(1, "CMC_Sequence_Runner::setVolume 0x1006a740 (missing argument)")) return {};
    int v = a[0].toInt();
    // setVolume 0x1006a740 ((v - 800) * 3200 / 800), setPanning 0x1006a7a0 ((v - 400) * 3200 / 400, seqPanDivisor),
    // setFrequency 0x1006a820: stored on the root (CPlayable vt 0x9c / 0xa0 / 0xa4)
    if (m == "SETVOLUME") r->setVolume(seqVolumeCb(v));
    else if (m == "SETPAN") r->setPanning(seqPanCb(v));
    else r->setFrequency(v);
    return {};
}

// ---- CTreeSequence / CMultimediaTreeSequence (unreachable in riu: sequence.h) ---------------

void SeqTreeRiu::copyMembers(const SeqTreeRiu& o) {
    // CPlayable's members: the file name (+4), the flags, the type, the name, the window, the parameter (+0x34), the
    // events, parents (+0x4c), wait (+0x50), the last event (+0x54), volume / pan / frequency (+0x60..+0x68), the
    // observer; CSequencedPlayable's +0x70 (the children array: the same CXArray object in the dll, the same children
    // here) and +0x74; CTreeSequence's +0x78 / +0x7c
    name = o.name;
    parameter = o.parameter;
    lastEvent = o.lastEvent;
    events = o.events;
    volumeCb = o.volumeCb;
    panCb = o.panCb;
    freq = o.freq;
    mode = o.mode;
    waitMode = o.waitMode;
    visibleFlag = o.visibleFlag;
    playingFlag = o.playingFlag;
    paused = o.paused;
    parent = o.parent;
    observer = o.observer;
    sequence = o.sequence;
    finishSignalled = o.finishSignalled;
    parentsNo = o.parentsNo;
    children = o.children;
    current = o.current;
    counter = o.counter;
    word78 = o.word78;
    word7c = o.word7c;
}

SeqTreeRiu::SeqTreeRiu(const SeqTreeRiu& o) : SeqGroup(nullptr) { copyMembers(o); }

SeqTreeRiu& SeqTreeRiu::operator=(const SeqTreeRiu& o) {
    copyMembers(o);
    return *this;
}

void* SeqMultimediaTreeRiu::add(void* ctx, SeqNode* p, int ev) {
    leaked.push_back({p, ev});
    return addX(ctx, &leaked.back());
}

void* SeqMultimediaTreeRiu::addAnimation(void* ctx, const std::string& name, int ev) {
    // CAnimo(window +0x2c, name): the file loaded as a plain CAnimo
    auto a = std::make_shared<Animo>(scene_, nullptr);
    a->plainCAnimo = true;
    a->loadFile(name, true);
    leaked.push_back({nullptr, ev});
    void* r = addX(ctx, &leaked.back());
    // addX's 0: the animation's deleting dtor (vt 0 of its CPlayable part, 1), the record's word 0
    if (!r) a.reset();
    return r;
}

void* SeqMultimediaTreeRiu::addWAV(void* ctx, const std::string&) {
    void* r = addX(ctx, nullptr);
    // the fresh heap block was never written: its first word is whatever the heap left there, called through when
    // not 0. the port has no such word: a strict stop, else nothing called
    if (!r && strictMode())
        strictCrash("CMultimediaTreeSequence::addWAV 0x10083de0 / 0x10083e60 (vt 0 of an unwritten operator new(8) block)");
    leaked.push_back({nullptr, 0});
    return r;
}

SeqNode* seqCreateRiu(const SeqCreateRiuOps& ops, const std::string& name) {
    const void* e = ops.get ? ops.get(name) : nullptr;
    if (!e) return nullptr;
    SeqNode* root = ops.createPlayable ? ops.createPlayable(e) : nullptr;
    if (!root) return nullptr;
    for (const std::string& n : ops.childNames ? ops.childNames(e) : std::vector<std::string>{}) {
        SeqNode* p = seqCreateRiu(ops, n);
        if (p) {
            p->parentsNo++;
            root->addChild(p);
        }
    }
    return root;
}

extern const SeqOpsRiu seqOpsRiu;
const SeqOpsRiu seqOpsRiu = {
    &SeqGroup::playRiu,        &SeqGroup::stopRiu,        &SeqGroup::pauseRiu,
    &SeqGroup::resumeRiu,      &SeqGroup::seekRiu,        &SeqGroup::nextRiu,
    &SeqSpeaking::playRiu,     &SeqSpeaking::stopRiu,     &SeqSpeaking::setAnimationRiu,
    static_cast<void (SeqSpeaking::*)(const std::string&)>(&SeqSpeaking::applyRiu),
    static_cast<void (SeqSpeaking::*)(engine::SoundPlayer*)>(&SeqSpeaking::applyRiu),
    &SeqAnimoEvent::playRiu,   &Sequence::initRiu,        &Sequence::callRiu,
};

}
