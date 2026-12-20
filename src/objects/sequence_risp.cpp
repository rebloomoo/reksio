// risp's CMC_Sequence (RiSP-piklib61/PIKLib61.dll): its groups,
// speaking and simple nodes are riu's (objects/sequence_riu_risp.cpp); the object itself loads in its constructor,
// listens to the root alone, and its runner compares names
#include "objects/sequence.h"

#include "engine/engine.h"
#include "engine/game.h"
#include "engine/paths.h"
#include "objects/animo.h"
#include "objects/container.h"
#include "platform/vfs.h"
#include "script/interp.h"
#include "script/xstring.h"

#include <cstdio>

namespace bloomoo::objects {

// CMC_Sequence(CWindow*, CMC_Scene*, CMElement*) 0x1003ba90: FILENAME, the runner, the unit's resources (vt 0x9c),
// CMultimediaSequenceCreator::load 0x10044ec0 into +0x4c, the root's addNotifier(this) with no test of the root (no
// notifier for the unit), then initializeBehaviours. the load runs once, when the object is made (the Sequence ctor
// calls this under seqLoaderRisp): a behaviour of an object made before it that plays it from its ONINIT finds the
// tree, as the scene's resolveObjects makes every object before any init
void Sequence::loadRisp() {
    if (!loaded_) {
        engine::Engine* en = container_ ? container_->engine() : nullptr;
        if (en) {
            // a file CFile cannot open reads no line: no entry, a null root
            auto data = platform::vfs().read(engine::resolveFile(file_, container_->fileDir()));
            loaded_ = true;
            tree_ = loadSequence(*en, container_, data ? *data : std::string(), file_);
            if (tree_.root) {
                tree_.root->sequence = [this](SeqNode* n, int code) { onPlayableRisp(n, code); };
            } else if (strictMode()) {
                strictCrash("CMC_Sequence::CMC_Sequence 0x1003ba90 (CPlayable::addNotifier on a null root)");
            }
        }
    }
}

// init is CMC_Object::init (ONINIT); the load was the ctor's (one made with no scene loads here)
void Sequence::initRisp() {
    loadRisp();
    Object::init();
}

// onPlayableStarted 0x1003bd50 / onPlayableFinished 0x1003bdf0: the root's getLastPlayedEvent (vt 0x94: +0x90, which
// the read empties), onSignal("onStarted^" + it) (getBehaviour 0x10037850 upper cases the name), and
// onSignal("onStarted") when that finds no behaviour. no flag test: with no behaviour of the signal onSignal finds
// none either
void Sequence::onPlayableRisp(SeqNode*, int code) {
    const char* sig = code == 1 ? "ONSTARTED" : code == 3 ? "ONFINISHED" : nullptr;
    if (!sig) return;
    if (!tree_.root) {
        if (strictMode()) strictCrash("CMC_Sequence::onPlayableFinished 0x1003bdf0 (getLastPlayedEvent on a null +0x4c)");
        return;
    }
    std::string ev = tree_.root->lastEvent;
    if (engine::game().seqEventClears) tree_.root->lastEvent.clear();
    if (!onSignal(std::string(sig) + "^" + script::upper(ev))) onSignal(sig);
}

// CMC_Sequence_Runner::run 0x1003bf90: equalsIgnoreCase against play, stop, pause, resume, show, hide, isplaying in
// that order, anything else to CMC_Runner::run. every case calls through the sequence (+0x4c) with no test. PLAY is
// riu's (0x1003bfe6..0x1003c14e: one argument plays it; else the second names the ARRAY whose GETSIZE / GET fill the
// 'x' / 'X' of the event's parameter by CMultimediaSequenceCreator::getParameter 0x10045c60, setParameter, play);
// STOP always stop(TRUE) (0x1003c1c1: push 1, the argument not read); PAUSE / RESUME / SHOW / HIDE vt 0x34 / 0x38 /
// 0x88 / 0x8c; ISPLAYING a CMC_Bool of vt 0x4c
Value Sequence::callRisp(script::Ctx& ctx, const std::string& m, script::Args& a) {
    static const char* const kMethods[] = {"PLAY", "STOP", "PAUSE", "RESUME", "SHOW", "HIDE", "ISPLAYING"};
    bool known = false;
    for (const char* k : kMethods) known = known || script::equalsIgnoreCase(m, k);
    if (!known) return Object::call(ctx, m, a);
    SeqNode* r = tree_.root;
    if (!r) {
        if (strictMode()) strictCrash("CMC_Sequence_Runner::run 0x1003bf90 (no sequence: +0x4c null)");
        return {};
    }
    const std::string u = script::upper(m);
    if (u == "STOP") return r->stop(true), Value{};
    return callRiu(ctx, u, a);
}

// CSpeakingAnimation::setAnimation 0x10052840: no scene object is asked and no animation test: the unit's resources
// (+0xc0) by that name (get, the name lower cased as CXPair 0x10063f00 keeps it) give the CAnimo as it is; none: a
// new CAnimo(window, name) added to them and put on the screen (window +0x98) at 1000, PIXEL.ANN too. the animation
// it had is left as it was (no removeNotifier)
void SeqSpeaking::setAnimationRisp(const std::string& n) {
    animoName = n;
    UnitResources& ur = unitResources(eng_);
    auto a = std::static_pointer_cast<Animo>(ur.get(n, 'A'));
    if (a) {
        if (a->container()) {
            // the player of a scene ANIMO: the node must not outlive that object here
            Animo* sa = a.get();
            listOn(sa);
            sa->addSeq(this, nullptr, [this, sa]() {
                if (animo_ == sa) animo_ = nullptr;
                unlistFrom(sa);
            });
        }
        if (res_) res_->held.push_back(a);
        animo_ = a.get();
        return;
    }
    a = std::make_shared<Animo>(scene_, nullptr);
    a->plainCAnimo = true;
    a->setName(n);
    a->loadFile(n, true);
    ur.add(n, 'A', a);
    if (res_) res_->held.push_back(a);
    animo_ = a.get();
    eng_.canvas().put(animo_, 1000);
}

// CSequencedPlayable::get(CXString) 0x1004e9b0 (GameProfile::seqGet): the event's parameter (0x10047f70, the table
// +0x7c by the upper cased name) walked as the shared get does, but every child read through CXArray::at 0x10063e30:
// getRealPosition 0x10063b90 makes -1 the last child, and any index outside the array gives null. so mode 1 / 2 of an
// empty group and a '0' of an empty one, or a byte below '0', give null; the path read on from there calls vt 0x54 of
// that null (a crash), an emptied path returns it. mode 3 at a missing child, a mode of 0 or less and above 3 change
// nothing and the loop never ends (the shared get's hang). unreachable in risp: no reference but the export table
SeqNode* seqGetRisp(SeqGroup& g, const std::string& n) {
    std::string path = g.lookupEvent(n);
    SeqNode* cur = &g;
    auto at = [](SeqGroup* s, int i) -> SeqNode* {
        if (i == -1) i = (int)s->children.size() - 1;
        return i >= 0 && i < (int)s->children.size() ? s->children[(size_t)i] : nullptr;
    };
    while (!path.empty()) {
        if (!cur) {
            if (strictMode()) strictCrash("CSequencedPlayable::get 0x1004e9b0 (vt 0x54 of a null child)");
            return nullptr;
        }
        if (cur->type() != 7) break;
        auto* s = static_cast<SeqGroup*>(cur);
        const int m = s->mode;
        bool moved = false;
        if (m > 0 && m < 3) {
            cur = at(s, 0);
            moved = true;
        } else if (m == 3) {
            const int c = (signed char)path[0];
            const int idx = c < 0x3a ? c - 0x31 : c < 0x5b ? c - 0x38 : c - 0x3e;
            if (idx < (int)s->children.size()) {
                cur = at(s, idx);
                path = script::fromIndex(path, 1);
                moved = true;
            }
        }
        if (!moved) {
            if (strictMode()) {
                std::fprintf(stderr, "strict mode: the original hangs in CSequencedPlayable::get 0x1004e9b0 here\n");
                volatile bool spin = true;
                while (spin) {
                }
            }
            return cur;
        }
    }
    return cur;
}

extern const SeqOpsRiu seqOpsRisp;
const SeqOpsRiu seqOpsRisp = {
    &SeqGroup::playRiu,        &SeqGroup::stopRiu,        &SeqGroup::pauseRiu,
    &SeqGroup::resumeRiu,      &SeqGroup::seekRiu,        &SeqGroup::nextRiu,
    &SeqSpeaking::playRiu,     &SeqSpeaking::stopRiu,     &SeqSpeaking::setAnimationRisp,
    static_cast<void (SeqSpeaking::*)(const std::string&)>(&SeqSpeaking::applyRiu),
    static_cast<void (SeqSpeaking::*)(engine::SoundPlayer*)>(&SeqSpeaking::applyRiu),
    &SeqAnimoEvent::playRiu,   &Sequence::initRisp,       &Sequence::callRisp,
};

}
